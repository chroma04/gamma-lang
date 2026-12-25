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
typedef struct { uint64_t f0; uint8_t f1; uint8_t f2; uint8_t pe[6]; } gm_t553jgmqd1tlr;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t553jgmqd1tlr) == 16 && _Alignof(gm_t553jgmqd1tlr) == 8 && offsetof(gm_t553jgmqd1tlr, f0) == 0 && offsetof(gm_t553jgmqd1tlr, f1) == 8 && offsetof(gm_t553jgmqd1tlr, f2) == 9, "layout of `Slot(usize, bool)`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; uint8_t f3; uint8_t f4; uint8_t f5; uint8_t f6; uint8_t f7; uint8_t pe[3]; } gm_t88jm1dgsmkjs;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; gm_t9qkh0rsooc8d f5; gm_t9qkh0rsooc8d f6; gm_t9qkh0rsooc8d f7; gm_t9qkh0rsooc8d f8; gm_t9qkh0rsooc8d f9; } gm_tfh78knfg7urq;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { gm_t553jgmqd1tlr f0; uint8_t f1; uint8_t pe[7]; } gm_tk0j6u2miomub;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; } gm_tk22flr9mh3ql;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t9qkh0rsooc8d v1; void * v2; void * v3; gm_tibupt4dmcqai v4; gm_b16_8 v5; gm_b16_8 v6; gm_t9qkh0rsooc8d v7; } f1; } gm_t3fcbuehh3bs2;
_Static_assert(sizeof(gm_t88jm1dgsmkjs) == 40 && _Alignof(gm_t88jm1dgsmkjs) == 8 && offsetof(gm_t88jm1dgsmkjs, f0) == 0 && offsetof(gm_t88jm1dgsmkjs, f1) == 8 && offsetof(gm_t88jm1dgsmkjs, f2) == 16 && offsetof(gm_t88jm1dgsmkjs, f3) == 32 && offsetof(gm_t88jm1dgsmkjs, f4) == 33 && offsetof(gm_t88jm1dgsmkjs, f5) == 34 && offsetof(gm_t88jm1dgsmkjs, f6) == 35 && offsetof(gm_t88jm1dgsmkjs, f7) == 36, "layout of `Info`");
_Static_assert(sizeof(gm_tfh78knfg7urq) == 10 && _Alignof(gm_tfh78knfg7urq) == 1 && offsetof(gm_tfh78knfg7urq, f0) == 0 && offsetof(gm_tfh78knfg7urq, f1) == 1 && offsetof(gm_tfh78knfg7urq, f2) == 2 && offsetof(gm_tfh78knfg7urq, f3) == 3 && offsetof(gm_tfh78knfg7urq, f4) == 4 && offsetof(gm_tfh78knfg7urq, f5) == 5 && offsetof(gm_tfh78knfg7urq, f6) == 6 && offsetof(gm_tfh78knfg7urq, f7) == 7 && offsetof(gm_tfh78knfg7urq, f8) == 8 && offsetof(gm_tfh78knfg7urq, f9) == 9, "layout of `(Punct, Punct, Punct, Punct, Punct, Punct, Punct, Punct, Punct, Punct)`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tk0j6u2miomub) == 24 && _Alignof(gm_tk0j6u2miomub) == 8 && offsetof(gm_tk0j6u2miomub, f0) == 0 && offsetof(gm_tk0j6u2miomub, f1) == 16, "layout of `?Open`");
_Static_assert(sizeof(gm_tk22flr9mh3ql) == 3 && _Alignof(gm_tk22flr9mh3ql) == 1 && offsetof(gm_tk22flr9mh3ql, f0) == 0 && offsetof(gm_tk22flr9mh3ql, f1) == 1 && offsetof(gm_tk22flr9mh3ql, f2) == 2, "layout of `(Punct, Punct, Punct)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_t3fcbuehh3bs2 f1; } gm_t23tohc57ebhi;
_Static_assert(sizeof(gm_t3fcbuehh3bs2) == 32 && _Alignof(gm_t3fcbuehh3bs2) == 8 && offsetof(gm_t3fcbuehh3bs2, f0) == 0 && offsetof(gm_t3fcbuehh3bs2, f1) == 8, "layout of `TokenKind`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tm4pc0emhrv1g;
typedef struct { gm_t3fcbuehh3bs2 f0; gm_t3fcbuehh3bs2 f1; gm_t3fcbuehh3bs2 f2; gm_t3fcbuehh3bs2 f3; gm_t3fcbuehh3bs2 f4; gm_t3fcbuehh3bs2 f5; gm_t3fcbuehh3bs2 f6; gm_t3fcbuehh3bs2 f7; } gm_tstqsiik3hhv3;
_Static_assert(sizeof(gm_t23tohc57ebhi) == 64 && _Alignof(gm_t23tohc57ebhi) == 8 && offsetof(gm_t23tohc57ebhi, f0) == 0 && offsetof(gm_t23tohc57ebhi, f1) == 32, "layout of `(TokenKind, TokenKind)`");
_Static_assert(sizeof(gm_tm4pc0emhrv1g) == 48 && _Alignof(gm_tm4pc0emhrv1g) == 8 && offsetof(gm_tm4pc0emhrv1g, f0) == 0 && offsetof(gm_tm4pc0emhrv1g, f1) == 32, "layout of `Token`");
_Static_assert(sizeof(gm_tstqsiik3hhv3) == 256 && _Alignof(gm_tstqsiik3hhv3) == 8 && offsetof(gm_tstqsiik3hhv3, f0) == 0 && offsetof(gm_tstqsiik3hhv3, f1) == 32 && offsetof(gm_tstqsiik3hhv3, f2) == 64 && offsetof(gm_tstqsiik3hhv3, f3) == 96 && offsetof(gm_tstqsiik3hhv3, f4) == 128 && offsetof(gm_tstqsiik3hhv3, f5) == 160 && offsetof(gm_tstqsiik3hhv3, f6) == 192 && offsetof(gm_tstqsiik3hhv3, f7) == 224, "layout of `(TokenKind, TokenKind, TokenKind, TokenKind, TokenKind, TokenKind, TokenKind, TokenKind)`");
struct gm_fr_adjacent_close_065uhgl {
    gm_frame h;
    gm_tm4pc0emhrv1g l3; /* a */
    gm_tm4pc0emhrv1g l4; /* b */
    uint8_t ret;
};
struct gm_fr_all_white_1b9moim {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_classify_e96658j {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* infos */
    gm_trqfvmjtt4sij l5; /* stack */
    gm_trqfvmjtt4sij l6; /* pending_matches */
    gm_tm4pc0emhrv1g l11; /* t */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_contains_gkki4kq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_00kfno3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_d5p9g61 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_73v4ttb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ginsuqm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rqd6vee {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_is_label_colon_rkt3ka8 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_punct_hnuckjb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_at_lviicpm {
    gm_frame h;
    gm_t3fcbuehh3bs2 ret;
};
struct gm_fr_list_5dhgg4i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_hcibotv {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_hngjb9i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_pop_j4rpvm5 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_pop_u3dhp9e {
    gm_frame h;
    gm_tk0j6u2miomub ret;
};
struct gm_fr_push_0uvdq16 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_n6hbl90 {
    gm_frame h;
    gm_t88jm1dgsmkjs l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_ucgmlo2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3ifo8oj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_osbhhdi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_type_after_bracke_9p8imef {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_starts_with_non_white_o0cd8c4 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_tight_paren_keyword_rj4a6k9 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_tight_paren_prev_p7h76um {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_type_follows_2br4pnf {
    gm_frame h;
    uint8_t ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq2ceic3f8rp(const uint8_t *a, const uint8_t *b);
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b);
inline bool gm_eq7mri15hk78(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbdg26q4aml(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbihgc69jv3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqk7n1cdvnss(const uint8_t *a, const uint8_t *b);
inline bool gm_eqpa2btif7eh(const uint8_t *a, const uint8_t *b);
inline bool gm_eqrv7v3j3o54(const uint8_t *a, const uint8_t *b);
inline bool gm_eqt7ftn1841u(const uint8_t *a, const uint8_t *b);
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) uint8_t gm_f_adjacent_close_065uhgl(gm_b16_8 a0, gm_b16_8 a1, uint64_t a2);
inline __attribute__((aligned(4))) uint8_t gm_f_all_white_1b9moim(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_classify_e96658j(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_classify_e96658j_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_classify_e96658j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_00kfno3(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_d5p9g61(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ginsuqm(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rqd6vee(void);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_hdeg351(gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_label_colon_rkt3ka8(gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_punct_hnuckjb(const void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) uint8_t gm_f_is_punct_hnuckjb_c(gm_t3fcbuehh3bs2 a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) void gm_f_kind_at_lviicpm(void *gm_out, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_t3fcbuehh3bs2 gm_f_kind_at_lviicpm_c(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_last_line_hk6q5l4(gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hcibotv(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hcibotv_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hcibotv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hngjb9i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hngjb9i_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hngjb9i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_pop_j4rpvm5(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_u3dhp9e(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_punct_text_ov4r40u(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0uvdq16(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t553jgmqd1tlr a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0uvdq16_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t553jgmqd1tlr a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0uvdq16_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t553jgmqd1tlr a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_n6hbl90(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_n6hbl90_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_n6hbl90_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3ifo8oj(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3ifo8oj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3ifo8oj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_osbhhdi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_osbhhdi_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_osbhhdi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) uint8_t gm_f_starts_type_after_bracke_9p8imef(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_starts_type_after_bracke_9p8imef_c(gm_t3fcbuehh3bs2 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_non_white_o0cd8c4(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_tight_paren_keyword_rj4a6k9(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) uint8_t gm_f_tight_paren_prev_p7h76um(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_tight_paren_prev_p7h76um_c(gm_t3fcbuehh3bs2 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_jv6c0jh(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_type_follows_2br4pnf(gm_b16_8 a0, uint64_t a1);
extern const uint8_t gm_sm7emfdvcb7c2[3];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src3d0v42kavhv7[];
extern const char gm_src8kcterbt0p7b[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_stugmrojdno85[6];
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
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eq7mri15hk78(const uint8_t *a, const uint8_t *b) {
    if (a[8] != b[8]) return false;
    return !a[8] || gm_eq6groq37ram(a, b);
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
inline __attribute__((aligned(4))) void gm_f_deinit_00kfno3(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_00kfno3 F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)16ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_ginsuqm();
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
inline __attribute__((aligned(4))) void gm_f_deinit_d5p9g61(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_d5p9g61 F;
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
    gm_b16_8 t21 = gm_f_empty_slice_73v4ttb();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_73v4ttb F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ginsuqm(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ginsuqm F;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_punct_hnuckjb(const void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_punct_hnuckjb F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    gm_t9qkh0rsooc8d gm_l1; /* p */
    gm_t9qkh0rsooc8d gm_l2; /* q */
    GM_STACK_CHECK_SHALLOW(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    uint8_t gm_l3;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)8ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t7 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a0) + 8));
            gm_l2 = t7;
            gm_t9qkh0rsooc8d t8 = gm_l2;
            gm_t9qkh0rsooc8d t9 = gm_l1;
            uint8_t t10 = (gm_eqv3tj1pu43g(((uint8_t *)&t8), ((uint8_t *)&t9)));
            gm_l3 = t10;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 54, 51);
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
inline __attribute__((aligned(4))) void gm_f_kind_at_lviicpm(void *gm_out, gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_at_lviicpm F;
    gm_b16_8 gm_l0; /* toks */
    uint64_t gm_l1; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t4 = (t2 < t3);
    if (t4) {
        void * t5 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t7 = gm_l1;
        memmove(gm_out, (((uint8_t *)t5) + (uintptr_t)t7 * 48), 32);
        goto gm_fdone;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3fcbuehh3bs2 *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3fcbuehh3bs2 *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3fcbuehh3bs2 *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t3fcbuehh3bs2 *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t3fcbuehh3bs2 *)gm_out) + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t3fcbuehh3bs2 *)gm_out) + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t3fcbuehh3bs2 *)gm_out) + 0), ((uint8_t)9ULL));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5dhgg4i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_73v4ttb();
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
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5dhgg4i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_73v4ttb();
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
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5dhgg4i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_73v4ttb();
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
inline __attribute__((aligned(4))) void gm_f_list_hcibotv(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hcibotv F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rqd6vee();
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
inline __attribute__((aligned(4))) void gm_f_list_hcibotv_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hcibotv F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rqd6vee();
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
inline __attribute__((aligned(4))) void gm_f_list_hcibotv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hcibotv F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rqd6vee();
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
inline __attribute__((aligned(4))) void gm_f_list_hngjb9i(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hngjb9i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ginsuqm();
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
inline __attribute__((aligned(4))) void gm_f_list_hngjb9i_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hngjb9i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ginsuqm();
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
inline __attribute__((aligned(4))) void gm_f_list_hngjb9i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hngjb9i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ginsuqm();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_pop_j4rpvm5(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_j4rpvm5 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* x */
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
        gm_tf5srh4mp4b3i t6;
        memset(&t6, 0, sizeof t6);
        F.ret = t6;
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint64_t t10 = gm_l1;
    uint64_t x13 = t10;
    uint64_t r11 = (uint64_t)(x13 - ((uint64_t)1ULL)); bool o12 = r11 > x13;
    if (o12) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
    uint64_t t14 = r11;
    if ((uintptr_t)t14 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t14, t9, gm_srcrgc9bkquf6nr, 148, 10);
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t8) + (uintptr_t)t14 * 8));
    gm_l2 = t15;
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t17) + 8));
    uint64_t t20 = gm_l1;
    uint64_t x23 = t20;
    uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
    if (o22) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t24 = r21;
    uint64_t t25 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t26 = (uintptr_t)t24;
    if (t25 > t26 || t26 > (uintptr_t)t19) gm_trap_slice(t25, t26, t19, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t27 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t28);
    uint64_t t29 = gm_l2;
    gm_tf5srh4mp4b3i t30;
    GM_ST(uint8_t, (uint8_t *)&t30 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t30 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t30 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t30), t29);
    ((uint8_t *)&t30)[8] = 1;
    F.ret = t30;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_u3dhp9e(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_u3dhp9e F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_t553jgmqd1tlr gm_l2; /* x */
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
        memset(&(*(gm_tk0j6u2miomub *)gm_out), 0, sizeof (*(gm_tk0j6u2miomub *)gm_out));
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
    gm_t553jgmqd1tlr t14 = GM_LD(gm_t553jgmqd1tlr, (((uint8_t *)t7) + (uintptr_t)t13 * 16));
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
    gm_t553jgmqd1tlr t28 = gm_l2;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tk0j6u2miomub *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tk0j6u2miomub *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tk0j6u2miomub *)gm_out) + 20, 0);
    GM_ST(gm_t553jgmqd1tlr, ((uint8_t *)&(*(gm_tk0j6u2miomub *)gm_out)), t28);
    ((uint8_t *)&(*(gm_tk0j6u2miomub *)gm_out))[16] = 1;
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0uvdq16(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t553jgmqd1tlr a1) {
    struct gm_fr_push_0uvdq16 F;
    void * gm_l0; /* l */
    gm_t553jgmqd1tlr gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_ginsuqm();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3ifo8oj((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t553jgmqd1tlr t15 = gm_l1;
    GM_ST(gm_t553jgmqd1tlr, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0uvdq16_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t553jgmqd1tlr a1) {
    struct gm_fr_push_0uvdq16 F;
    void * gm_l0; /* l */
    gm_t553jgmqd1tlr gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_ginsuqm();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3ifo8oj_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t553jgmqd1tlr t15 = gm_l1;
    GM_ST(gm_t553jgmqd1tlr, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0uvdq16_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t553jgmqd1tlr a1) {
    struct gm_fr_push_0uvdq16 F;
    void * gm_l0; /* l */
    gm_t553jgmqd1tlr gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_ginsuqm();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3ifo8oj_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t553jgmqd1tlr t15 = gm_l1;
    GM_ST(gm_t553jgmqd1tlr, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_n6hbl90(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_n6hbl90 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_rqd6vee();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_osbhhdi((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_n6hbl90_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_n6hbl90 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_rqd6vee();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_osbhhdi_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_n6hbl90_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_n6hbl90 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_rqd6vee();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_osbhhdi_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3ifo8oj(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3ifo8oj F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3ifo8oj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3ifo8oj F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3ifo8oj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3ifo8oj F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_osbhhdi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_osbhhdi F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_osbhhdi_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_osbhhdi F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_osbhhdi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_osbhhdi F;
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
inline __attribute__((aligned(4))) uint8_t gm_f_tight_paren_prev_p7h76um(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tight_paren_prev_p7h76um F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    gm_t9qkh0rsooc8d gm_l1; /* kw */
    GM_STACK_CHECK_SHALLOW(&F, 42u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l2;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)2ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t7 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a0) + 8));
            gm_l1 = t7;
            gm_t9qkh0rsooc8d t8 = gm_l1;
            uint8_t t9 = gm_f_tight_paren_keyword_rj4a6k9(t8);
            gm_l2 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 48, 49);
    }
gm_lb1:;
    uint8_t t10 = gm_l2;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_adjacent_close_065uhgl(gm_b16_8 a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_adjacent_close_065uhgl F;
    gm_b16_8 gm_l0; /* src */
    gm_b16_8 gm_l1; /* toks */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l5;
    uint64_t t2 = gm_l2;
    uint64_t r3; bool o4 = __builtin_add_overflow(t2, ((uint64_t)1ULL), &r3);
    if (o4) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 255, 8);
    uint64_t t5 = r3;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t7 = (t5 >= t6);
    if (t7) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t8 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t10 = gm_l2;
        if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_src8kcterbt0p7b, 256, 10);
        memmove(((uint8_t *)&F.l3), (((uint8_t *)t8) + (uintptr_t)t10 * 48), 48);
    }
    {
        void * t11 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t13 = gm_l2;
        uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)1ULL), &r14);
        if (o15) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 257, 15);
        uint64_t t16 = r14;
        if ((uintptr_t)t16 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t16, t12, gm_src8kcterbt0p7b, 257, 10);
        memmove(((uint8_t *)&F.l4), (((uint8_t *)t11) + (uintptr_t)t16 * 48), 48);
    }
    {
        gm_t9qkh0rsooc8d t17;
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)67ULL));
        uint8_t t18 = gm_f_is_punct_hnuckjb(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&F.l4)), t17);
        if (t18) {
            void * t19 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint32_t t21 = GM_LD(uint32_t, ((((uint8_t *)&F.l3) + 32) + 8));
            uint32_t t22 = GM_LD(uint32_t, ((((uint8_t *)&F.l4) + 32) + 4));
            uint64_t t23 = (uintptr_t)t21;
            uint64_t t24 = (uintptr_t)t22;
            if (t23 > t24 || t24 > (uintptr_t)t20) gm_trap_slice(t23, t24, t20, gm_src8kcterbt0p7b, 258, 45);
            uint64_t t25 = ((uintptr_t)t22) - (uintptr_t)t21;
            gm_b16_8 t26;
            GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t19 + (uintptr_t)t21 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
            uint8_t t27 = gm_f_all_white_1b9moim(t26);
            gm_l5 = t27;
        } else {
            gm_l5 = ((uint8_t)0);
        }
    }
    uint8_t t28 = gm_l5;
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_classify_e96658j(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_classify_e96658j F;
    gm_b16_8 gm_l0; /* src */
    gm_b16_8 gm_l1; /* toks */
    uint8_t gm_l3; /* ends */
    gm_tf5srh4mp4b3i gm_l4; /* prev */
    gm_tf5srh4mp4b3i gm_l7; /* colon_at */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    uint64_t gm_l12; /* lo */
    uint64_t gm_l13; /* hi */
    uint8_t gm_l14; /* tb */
    uint8_t gm_l15; /* ta */
    uint8_t gm_l16; /* open */
    uint8_t gm_l17; /* close */
    uint8_t gm_l18; /* match_body */
    gm_b16_8 gm_l19; /* txt */
    uint64_t gm_l20; /* p */
    gm_t3fcbuehh3bs2 gm_l21; /* prev_kind */
    uint8_t gm_l22; /* operand_before */
    uint64_t gm_l23; /* c */
    gm_b16_8 gm_l24; /* s */
    gm_t9qkh0rsooc8d gm_l25; /* k */
    gm_t9qkh0rsooc8d gm_l26; /* p */
    uint8_t gm_l27; /* attr */
    gm_tk0j6u2miomub gm_l28; /* popped */
    gm_t553jgmqd1tlr gm_l29; /* o */
    uint8_t gm_l30; /* starts_line */
    gm_b16_8 gm_l31; /* word */
    GM_STACK_CHECK(&F, 2839u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij gm_l32;
    uint8_t gm_l33;
    uint8_t gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    uint8_t gm_l41;
    uint8_t gm_l42;
    gm_tf5srh4mp4b3i gm_l43;
    uint8_t gm_l44;
    gm_tf5srh4mp4b3i gm_l45;
    {
        {
            {
                gm_trqfvmjtt4sij t93;
                gm_f_list_hcibotv((void *)&t93, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t93;
                gm_l3 = ((uint8_t)0);
                gm_tf5srh4mp4b3i t94;
                memset(&t94, 0, sizeof t94);
                gm_l4 = t94;
                gm_trqfvmjtt4sij t95;
                gm_f_list_hngjb9i((void *)&t95, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t95;
                gm_trqfvmjtt4sij t96;
                gm_f_list_5dhgg4i((void *)&t96, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld92_1;
                }
                F.l6 = t96;
                gm_tf5srh4mp4b3i t97;
                memset(&t97, 0, sizeof t97);
                gm_l7 = t97;
                gm_l9 = ((uint64_t)0ULL);
                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                gm_l8 = t98;
                {
                    for (;;) {
                        {
                            uint64_t t99 = gm_l9;
                            uint64_t t100 = gm_l8;
                            uint8_t t101 = (t99 < t100);
                            if (!t101) {
                                goto gm_lb2;
                            }
                            {
                                {
                                    {
                                        {
                                            {
                                                uint64_t t102 = gm_l9;
                                                gm_l10 = t102;
                                                void * t103 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                uint64_t t105 = gm_l10;
                                                memmove(((uint8_t *)&F.l11), (((uint8_t *)t103) + (uintptr_t)t105 * 48), 48);
                                                uint32_t t106 = GM_LD(uint32_t, ((((uint8_t *)&F.l11) + 32) + 4));
                                                uint64_t t107 = (uint64_t)t106;
                                                gm_l12 = t107;
                                                uint32_t t108 = GM_LD(uint32_t, ((((uint8_t *)&F.l11) + 32) + 8));
                                                uint64_t t109 = (uint64_t)t108;
                                                gm_l13 = t109;
                                                gm_l14 = ((uint8_t)0);
                                                gm_l15 = ((uint8_t)0);
                                                gm_l16 = ((uint8_t)0);
                                                gm_l17 = ((uint8_t)0);
                                                gm_l18 = ((uint8_t)0);
                                                gm_b16_8 t110;
                                                GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sr4qbrk6tlgaa));
                                                GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(0));
                                                gm_l19 = t110;
                                                {
                                                    {
                                                        uint8_t t111 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                                                        if (!t111) {
                                                            goto gm_lb8;
                                                        }
                                                        uint64_t t112 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                                                        gm_l20 = t112;
                                                        void * t113 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                        uint64_t t115 = gm_l20;
                                                        if ((uintptr_t)t115 >= (uintptr_t)(t114)) gm_trap_index((uintptr_t)t115, t114, gm_src8kcterbt0p7b, 123, 38);
                                                        memmove(((uint8_t *)&gm_l21), (((uint8_t *)t113) + (uintptr_t)t115 * 48), 32);
                                                        goto gm_lb7;
                                                    }
gm_lb8:;
                                                    GM_ST(uint8_t, (uint8_t *)&gm_l21 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&gm_l21 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&gm_l21 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l21 + 8, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l21 + 16, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l21 + 24, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&gm_l21 + 0), ((uint8_t)9ULL));
                                                }
gm_lb7:;
                                                uint8_t t116 = gm_l3;
                                                if (t116) {
                                                    gm_t9qkh0rsooc8d t117;
                                                    GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)67ULL));
                                                    uint8_t t118 = gm_f_is_punct_hnuckjb(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l21)), t117);
                                                    uint8_t t119 = (uint8_t)!t118;
                                                    gm_l33 = t119;
                                                } else {
                                                    gm_l33 = ((uint8_t)0);
                                                }
                                                uint8_t t120 = gm_l33;
                                                gm_l22 = t120;
                                                gm_t9qkh0rsooc8d t121;
                                                GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)58ULL));
                                                gm_t9qkh0rsooc8d t122;
                                                GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)57ULL));
                                                gm_t9qkh0rsooc8d t123;
                                                GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)66ULL));
                                                gm_t9qkh0rsooc8d t124;
                                                GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)67ULL));
                                                gm_t9qkh0rsooc8d t125;
                                                GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)60ULL));
                                                gm_t9qkh0rsooc8d t126;
                                                GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)22ULL));
                                                gm_t9qkh0rsooc8d t127;
                                                GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)54ULL));
                                                gm_t9qkh0rsooc8d t128;
                                                GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)55ULL));
                                                gm_t3fcbuehh3bs2 t129;
                                                GM_ST(uint8_t, (uint8_t *)&t129 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t129 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t129 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t129 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t129 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t129 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t129 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t129 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t129 + 8), t121);
                                                gm_t3fcbuehh3bs2 t130;
                                                GM_ST(uint8_t, (uint8_t *)&t130 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t130 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t130 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t130 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t130 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t130 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t130 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t130 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t130 + 8), t122);
                                                gm_t3fcbuehh3bs2 t131;
                                                GM_ST(uint8_t, (uint8_t *)&t131 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t131 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t131 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t131 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t131 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t131 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t131 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t131 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t131 + 8), t123);
                                                gm_t3fcbuehh3bs2 t132;
                                                GM_ST(uint8_t, (uint8_t *)&t132 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t132 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t132 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t132 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t132 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t132 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t132 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t132 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t132 + 8), t124);
                                                gm_t3fcbuehh3bs2 t133;
                                                GM_ST(uint8_t, (uint8_t *)&t133 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t133 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t133 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t133 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t133 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t133 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t133 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t133 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t133 + 8), t125);
                                                gm_t3fcbuehh3bs2 t134;
                                                GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t134 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t134 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t134 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t134 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t134 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t134 + 8), t126);
                                                gm_t3fcbuehh3bs2 t135;
                                                GM_ST(uint8_t, (uint8_t *)&t135 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t135 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t135 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t135 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t135 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t135 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t135 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 8), t127);
                                                gm_t3fcbuehh3bs2 t136;
                                                GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t136 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t136 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t136 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t136 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t136 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t136 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t136 + 8), t128);
                                                gm_tstqsiik3hhv3 t137;
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 0), t129);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 32), t130);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 64), t131);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 96), t132);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 128), t133);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 160), t134);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 192), t135);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 224), t136);
                                                gm_t3fcbuehh3bs2 t138 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l11));
                                                uint8_t t139 = 0;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 0, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 32, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 64, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 96, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 128, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 160, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 192, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 224, ((uint8_t *)&t138))) t139 = 1;
                                                uint8_t t140 = (uint8_t)(t139);
                                                if (t140) {
                                                    gm_tf5srh4mp4b3i t141;
                                                    memset(&t141, 0, sizeof t141);
                                                    gm_l7 = t141;
                                                }
                                            }
                                            {
                                                gm_t9qkh0rsooc8d t142;
                                                GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)63ULL));
                                                gm_t9qkh0rsooc8d t143;
                                                GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)65ULL));
                                                gm_t3fcbuehh3bs2 t144;
                                                GM_ST(uint8_t, (uint8_t *)&t144 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t144 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t144 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t144 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t144 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t144 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t144 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t144 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t144 + 8), t142);
                                                gm_t3fcbuehh3bs2 t145;
                                                GM_ST(uint8_t, (uint8_t *)&t145 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t145 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t145 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t145 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t145 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t145 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t145 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t145 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t145 + 8), t143);
                                                gm_t23tohc57ebhi t146;
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t146 + 0), t144);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t146 + 32), t145);
                                                gm_t3fcbuehh3bs2 t147 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l11));
                                                uint8_t t148 = 0;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t146) + 0, ((uint8_t *)&t147))) t148 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t146) + 32, ((uint8_t *)&t147))) t148 = 1;
                                                uint8_t t149 = (uint8_t)(t148);
                                                if (t149) {
                                                    {
                                                        {
                                                            uint8_t t150 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
                                                            if (!t150) {
                                                                goto gm_lb10;
                                                            }
                                                            uint64_t t151 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                                                            gm_l23 = t151;
                                                            uint64_t t152 = gm_l23;
                                                            uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                            uint8_t t154 = (t152 >= t153);
                                                            if (!t154) {
                                                                goto gm_lb10;
                                                            }
                                                            gm_tf5srh4mp4b3i t155;
                                                            memset(&t155, 0, sizeof t155);
                                                            gm_l7 = t155;
                                                            goto gm_lb9;
                                                        }
gm_lb10:;
                                                    }
gm_lb9:;
                                                }
                                                {
                                                    {
                                                        {
                                                            uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                            uint8_t t157 = (uint8_t)(t156 == ((uint8_t)9ULL));
                                                            if (!t157) {
                                                                goto gm_lb12;
                                                            }
                                                            goto gm_lb2;
                                                        }
gm_lb12:;
                                                        {
                                                            uint8_t t158 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                            uint8_t t159 = (uint8_t)(t158 == ((uint8_t)0ULL));
                                                            if (!t159) {
                                                                goto gm_lb13;
                                                            }
                                                            gm_b16_8 t160 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 8));
                                                            gm_l24 = t160;
                                                            gm_b16_8 t161 = gm_l24;
                                                            gm_b16_8 t162;
                                                            GM_ST(void *, (uint8_t *)&t162, (void *)(gm_stugmrojdno85));
                                                            GM_ST(uintptr_t, (uint8_t *)&t162 + 8, (uintptr_t)(5));
                                                            uint8_t t163 = (!gm_eq0iqiubfm7e(((uint8_t *)&t161), ((uint8_t *)&t162)));
                                                            gm_l3 = t163;
                                                            goto gm_lb11;
                                                        }
gm_lb13:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t165 = (uint8_t)(t164 == ((uint8_t)1ULL));
                                                                    if (!t165) {
                                                                        goto gm_lb16;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb16:;
                                                                {
                                                                    uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t167 = (uint8_t)(t166 == ((uint8_t)3ULL));
                                                                    if (!t167) {
                                                                        goto gm_lb17;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb17:;
                                                                {
                                                                    uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t169 = (uint8_t)(t168 == ((uint8_t)4ULL));
                                                                    if (!t169) {
                                                                        goto gm_lb18;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb18:;
                                                                {
                                                                    uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t171 = (uint8_t)(t170 == ((uint8_t)5ULL));
                                                                    if (!t171) {
                                                                        goto gm_lb19;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb19:;
                                                                {
                                                                    uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t173 = (uint8_t)(t172 == ((uint8_t)6ULL));
                                                                    if (!t173) {
                                                                        goto gm_lb20;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb20:;
                                                                goto gm_lb14;
                                                            }
gm_lb15:;
                                                            gm_l3 = ((uint8_t)1);
                                                            goto gm_lb11;
                                                        }
gm_lb14:;
                                                        {
                                                            uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                            uint8_t t175 = (uint8_t)(t174 == ((uint8_t)7ULL));
                                                            if (!t175) {
                                                                goto gm_lb21;
                                                            }
                                                            gm_l3 = ((uint8_t)0);
                                                            goto gm_lb11;
                                                        }
gm_lb21:;
                                                        {
                                                            uint8_t t176 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                            uint8_t t177 = (uint8_t)(t176 == ((uint8_t)2ULL));
                                                            if (!t177) {
                                                                goto gm_lb22;
                                                            }
                                                            gm_t9qkh0rsooc8d t178 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l11) + 8));
                                                            gm_l25 = t178;
                                                            gm_t9qkh0rsooc8d t179 = gm_l25;
                                                            uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)&t179) + 0));
                                                            uint8_t t181 = (uint8_t)((t180 == ((uint8_t)17ULL)));
                                                            gm_t9qkh0rsooc8d t182;
                                                            GM_ST(uint8_t, ((uint8_t *)&t182 + 0), ((uint8_t)17ULL));
                                                            if (t181) {
                                                                void * t183 = (void *)((uint8_t *)&F.l6);
                                                                uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                                gm_b0_1 t185 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t183, t184);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ld92_2;
                                                                }
                                                            }
                                                            gm_t9qkh0rsooc8d t186 = gm_l25;
                                                            gm_t9qkh0rsooc8d t187;
                                                            GM_ST(uint8_t, ((uint8_t *)&t187 + 0), ((uint8_t)25ULL));
                                                            gm_t9qkh0rsooc8d t188;
                                                            GM_ST(uint8_t, ((uint8_t *)&t188 + 0), ((uint8_t)10ULL));
                                                            gm_t9qkh0rsooc8d t189;
                                                            GM_ST(uint8_t, ((uint8_t *)&t189 + 0), ((uint8_t)19ULL));
                                                            gm_tk22flr9mh3ql t190;
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t190 + 0), t187);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t190 + 1), t188);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t190 + 2), t189);
                                                            uint8_t t191 = 0;
                                                            if (gm_eq2ceic3f8rp(((uint8_t *)&t190) + 0, ((uint8_t *)&t186))) t191 = 1;
                                                            if (gm_eq2ceic3f8rp(((uint8_t *)&t190) + 1, ((uint8_t *)&t186))) t191 = 1;
                                                            if (gm_eq2ceic3f8rp(((uint8_t *)&t190) + 2, ((uint8_t *)&t186))) t191 = 1;
                                                            uint8_t t192 = (uint8_t)(t191);
                                                            gm_l3 = t192;
                                                            goto gm_lb11;
                                                        }
gm_lb22:;
                                                    }
                                                    {
                                                        {
                                                            {
                                                                uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                uint8_t t194 = (uint8_t)(t193 == ((uint8_t)8ULL));
                                                                if (!t194) {
                                                                    goto gm_lb23;
                                                                }
                                                                gm_t9qkh0rsooc8d t195 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l11) + 8));
                                                                gm_l26 = t195;
                                                                {
                                                                    {
                                                                        {
                                                                            uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t197 = (uint8_t)(t196 == ((uint8_t)62ULL));
                                                                            if (!t197) {
                                                                                goto gm_lb25;
                                                                            }
                                                                            uint8_t t198 = gm_l3;
                                                                            if (t198) {
                                                                                gm_l36 = ((uint8_t)1);
                                                                            } else {
                                                                                uint8_t t199 = gm_f_tight_paren_prev_p7h76um(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l21)));
                                                                                gm_l36 = t199;
                                                                            }
                                                                            uint8_t t200 = gm_l36;
                                                                            if (t200) {
                                                                                gm_l35 = ((uint8_t)1);
                                                                            } else {
                                                                                {
                                                                                    {
                                                                                        uint8_t t201 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                                                        uint8_t t202 = (uint8_t)(t201 == ((uint8_t)7ULL));
                                                                                        if (!t202) {
                                                                                            goto gm_lb27;
                                                                                        }
                                                                                        gm_l37 = ((uint8_t)1);
                                                                                        goto gm_lb26;
                                                                                    }
gm_lb27:;
                                                                                    {
                                                                                        uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                                                        uint8_t t204 = (uint8_t)(t203 == ((uint8_t)6ULL));
                                                                                        if (!t204) {
                                                                                            goto gm_lb28;
                                                                                        }
                                                                                        gm_l37 = ((uint8_t)1);
                                                                                        goto gm_lb26;
                                                                                    }
gm_lb28:;
                                                                                    {
                                                                                        gm_l37 = ((uint8_t)0);
                                                                                        goto gm_lb26;
                                                                                    }
gm_lb29:;
                                                                                    gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 145, 65);
                                                                                }
gm_lb26:;
                                                                                uint8_t t205 = gm_l37;
                                                                                gm_l35 = t205;
                                                                            }
                                                                            uint8_t t206 = gm_l35;
                                                                            if (t206) {
                                                                                gm_l34 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_t9qkh0rsooc8d t207;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)46ULL));
                                                                                uint8_t t208 = gm_f_is_punct_hnuckjb(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l21)), t207);
                                                                                gm_l34 = t208;
                                                                            }
                                                                            uint8_t t209 = gm_l34;
                                                                            gm_l14 = t209;
                                                                            gm_l15 = ((uint8_t)1);
                                                                            gm_l16 = ((uint8_t)1);
                                                                            {
                                                                                {
                                                                                    uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                                                    uint8_t t211 = (uint8_t)(t210 == ((uint8_t)7ULL));
                                                                                    if (!t211) {
                                                                                        goto gm_lb31;
                                                                                    }
                                                                                    gm_l27 = ((uint8_t)1);
                                                                                    goto gm_lb30;
                                                                                }
gm_lb31:;
                                                                                {
                                                                                    gm_l27 = ((uint8_t)0);
                                                                                    goto gm_lb30;
                                                                                }
gm_lb32:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 148, 29);
                                                                            }
gm_lb30:;
                                                                            void * t212 = (void *)((uint8_t *)&F.l5);
                                                                            uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                            uint8_t t214 = gm_l27;
                                                                            gm_t553jgmqd1tlr t215;
                                                                            GM_ST(uint16_t, (uint8_t *)&t215 + 10, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&t215 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t215 + 0), t213);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t215 + 8), ((uint8_t)0));
                                                                            GM_ST(uint8_t, ((uint8_t *)&t215 + 9), t214);
                                                                            gm_b0_1 t216 = gm_f_push_0uvdq16((void *)NULL, cx, NULL, t212, t215);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ld92_2;
                                                                            }
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb25:;
                                                                        {
                                                                            uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t218 = (uint8_t)(t217 == ((uint8_t)64ULL));
                                                                            if (!t218) {
                                                                                goto gm_lb33;
                                                                            }
                                                                            uint8_t t219 = gm_l3;
                                                                            gm_l14 = t219;
                                                                            gm_l15 = ((uint8_t)1);
                                                                            gm_l16 = ((uint8_t)1);
                                                                            void * t220 = (void *)((uint8_t *)&F.l5);
                                                                            uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                            uint8_t t222 = gm_l3;
                                                                            uint8_t t223 = (uint8_t)!t222;
                                                                            gm_t553jgmqd1tlr t224;
                                                                            GM_ST(uint16_t, (uint8_t *)&t224 + 10, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&t224 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t224 + 0), t221);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t224 + 8), t223);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t224 + 9), ((uint8_t)0));
                                                                            gm_b0_1 t225 = gm_f_push_0uvdq16((void *)NULL, cx, NULL, t220, t224);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ld92_2;
                                                                            }
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb33:;
                                                                    }
                                                                    {
                                                                        {
                                                                            uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t227 = (uint8_t)(t226 == ((uint8_t)66ULL));
                                                                            if (!t227) {
                                                                                goto gm_lb34;
                                                                            }
                                                                            {
                                                                                {
                                                                                    uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                                                    uint8_t t229 = (t228 > ((uint64_t)0ULL));
                                                                                    if (!t229) {
                                                                                        goto gm_lb36;
                                                                                    }
                                                                                    void * t230 = GM_LD(void *, ((uint8_t *)&F.l6));
                                                                                    uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                                                    uint64_t t232 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                                                    uint64_t x235 = t232;
                                                                                    uint64_t r233 = (uint64_t)(x235 - ((uint64_t)1ULL)); bool o234 = r233 > x235;
                                                                                    if (o234) gm_trap("integer overflow in `-`", gm_src8kcterbt0p7b, 160, 68);
                                                                                    uint64_t t236 = r233;
                                                                                    if ((uintptr_t)t236 >= (uintptr_t)(t231)) gm_trap_index((uintptr_t)t236, t231, gm_src8kcterbt0p7b, 160, 52);
                                                                                    uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)t230) + (uintptr_t)t236 * 8));
                                                                                    uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                                                    uint8_t t239 = ((t237 == t238));
                                                                                    if (!t239) {
                                                                                        goto gm_lb36;
                                                                                    }
                                                                                    void * t240 = (void *)((uint8_t *)&F.l6);
                                                                                    gm_tf5srh4mp4b3i t241 = gm_f_pop_j4rpvm5(t240);
                                                                                    gm_l18 = ((uint8_t)1);
                                                                                    goto gm_lb35;
                                                                                }
gm_lb36:;
                                                                            }
gm_lb35:;
                                                                            gm_b16_8 t242 = gm_l0;
                                                                            gm_b16_8 t243 = gm_l1;
                                                                            uint64_t t244 = gm_l10;
                                                                            uint8_t t245 = gm_f_adjacent_close_065uhgl(t242, t243, t244);
                                                                            gm_l15 = t245;
                                                                            gm_l16 = ((uint8_t)1);
                                                                            void * t246 = (void *)((uint8_t *)&F.l5);
                                                                            uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                            gm_t553jgmqd1tlr t248;
                                                                            GM_ST(uint16_t, (uint8_t *)&t248 + 10, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&t248 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t248 + 0), t247);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t248 + 8), ((uint8_t)0));
                                                                            GM_ST(uint8_t, ((uint8_t *)&t248 + 9), ((uint8_t)0));
                                                                            gm_b0_1 t249 = gm_f_push_0uvdq16((void *)NULL, cx, NULL, t246, t248);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ld92_2;
                                                                            }
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb34:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t250 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t251 = (uint8_t)(t250 == ((uint8_t)63ULL));
                                                                                    if (!t251) {
                                                                                        goto gm_lb39;
                                                                                    }
                                                                                    goto gm_lb38;
                                                                                }
gm_lb39:;
                                                                                {
                                                                                    uint8_t t252 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t253 = (uint8_t)(t252 == ((uint8_t)65ULL));
                                                                                    if (!t253) {
                                                                                        goto gm_lb40;
                                                                                    }
                                                                                    goto gm_lb38;
                                                                                }
gm_lb40:;
                                                                                {
                                                                                    uint8_t t254 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t255 = (uint8_t)(t254 == ((uint8_t)67ULL));
                                                                                    if (!t255) {
                                                                                        goto gm_lb41;
                                                                                    }
                                                                                    goto gm_lb38;
                                                                                }
gm_lb41:;
                                                                                goto gm_lb37;
                                                                            }
gm_lb38:;
                                                                            gm_l17 = ((uint8_t)1);
                                                                            gm_l14 = ((uint8_t)1);
                                                                            void * t256 = (void *)((uint8_t *)&F.l5);
                                                                            gm_f_pop_u3dhp9e((void *)&gm_l28, t256);
                                                                            gm_l3 = ((uint8_t)1);
                                                                            {
                                                                                {
                                                                                    uint8_t t257 = (uint8_t)((((uint8_t *)&gm_l28))[16] != 0);
                                                                                    if (!t257) {
                                                                                        goto gm_lb43;
                                                                                    }
                                                                                    gm_t553jgmqd1tlr t258 = GM_LD(gm_t553jgmqd1tlr, ((uint8_t *)&gm_l28));
                                                                                    gm_l29 = t258;
                                                                                    uint8_t t259 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 9));
                                                                                    uint8_t t260 = (uint8_t)!t259;
                                                                                    gm_l3 = t260;
                                                                                    {
                                                                                        {
                                                                                            gm_t9qkh0rsooc8d t261 = gm_l26;
                                                                                            uint8_t t262 = GM_LD(uint8_t, (((uint8_t *)&t261) + 0));
                                                                                            uint8_t t263 = (uint8_t)((t262 == ((uint8_t)65ULL)));
                                                                                            if (!t263) {
                                                                                                goto gm_lb45;
                                                                                            }
                                                                                            uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 8));
                                                                                            if (!t264) {
                                                                                                goto gm_lb45;
                                                                                            }
                                                                                            gm_b16_8 t265 = gm_l1;
                                                                                            uint64_t t266 = gm_l10;
                                                                                            uint64_t r267; bool o268 = __builtin_add_overflow(t266, ((uint64_t)1ULL), &r267);
                                                                                            if (o268) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 176, 100);
                                                                                            uint64_t t269 = r267;
                                                                                            gm_t9qkh0rsooc8d t270;
                                                                                            GM_ST(uint8_t, ((uint8_t *)&t270 + 0), ((uint8_t)65ULL));
                                                                                            gm_t3fcbuehh3bs2 t271;
                                                                                            gm_f_kind_at_lviicpm((void *)&t271, t265, t269);
                                                                                            uint8_t t272 = gm_f_starts_type_after_bracke_9p8imef(&t271);
                                                                                            if (!t272) {
                                                                                                goto gm_lb45;
                                                                                            }
                                                                                            gm_l15 = ((uint8_t)1);
                                                                                            gm_l3 = ((uint8_t)0);
                                                                                            goto gm_lb44;
                                                                                        }
gm_lb45:;
                                                                                    }
gm_lb44:;
                                                                                    gm_t9qkh0rsooc8d t273 = gm_l26;
                                                                                    uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)&t273) + 0));
                                                                                    uint8_t t275 = (uint8_t)((t274 == ((uint8_t)67ULL)));
                                                                                    gm_t9qkh0rsooc8d t276;
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t276 + 0), ((uint8_t)67ULL));
                                                                                    if (t275) {
                                                                                        uint64_t t277 = GM_LD(uint64_t, ((uint8_t *)&gm_l29));
                                                                                        uint64_t r278; bool o279 = __builtin_add_overflow(t277, ((uint64_t)1ULL), &r278);
                                                                                        if (o279) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 181, 34);
                                                                                        uint64_t t280 = r278;
                                                                                        uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                        uint8_t t282 = ((t280 == t281));
                                                                                        if (t282) {
                                                                                            void * t283 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                                            uint64_t t284 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                                            void * t285 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                            uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                            uint64_t t287 = GM_LD(uint64_t, ((uint8_t *)&gm_l29));
                                                                                            if ((uintptr_t)t287 >= (uintptr_t)(t286)) gm_trap_index((uintptr_t)t287, t286, gm_src8kcterbt0p7b, 181, 76);
                                                                                            uint64_t t288 = GM_LD(uint64_t, ((((uint8_t *)t285) + (uintptr_t)t287 * 40) + 8));
                                                                                            uint64_t t289 = gm_l12;
                                                                                            uint64_t t290 = (uintptr_t)t288;
                                                                                            uint64_t t291 = (uintptr_t)t289;
                                                                                            if (t290 > t291 || t291 > (uintptr_t)t284) gm_trap_slice(t290, t291, t284, gm_src8kcterbt0p7b, 181, 72);
                                                                                            uint64_t t292 = ((uintptr_t)t289) - (uintptr_t)t288;
                                                                                            gm_b16_8 t293;
                                                                                            GM_ST(void *, (uint8_t *)&t293, (void *)(((uint8_t *)t283 + (uintptr_t)t288 * 1)));
                                                                                            GM_ST(uintptr_t, (uint8_t *)&t293 + 8, (uintptr_t)(t292));
                                                                                            uint8_t t294 = gm_f_all_white_1b9moim(t293);
                                                                                            gm_l38 = t294;
                                                                                        } else {
                                                                                            gm_l38 = ((uint8_t)0);
                                                                                        }
                                                                                        uint8_t t295 = gm_l38;
                                                                                        gm_l14 = t295;
                                                                                    }
                                                                                    goto gm_lb42;
                                                                                }
gm_lb43:;
                                                                            }
gm_lb42:;
                                                                            goto gm_lb24;
                                                                        }
gm_lb37:;
                                                                    }
                                                                    {
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t296 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t297 = (uint8_t)(t296 == ((uint8_t)57ULL));
                                                                                    if (!t297) {
                                                                                        goto gm_lb48;
                                                                                    }
                                                                                    goto gm_lb47;
                                                                                }
gm_lb48:;
                                                                                {
                                                                                    uint8_t t298 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t299 = (uint8_t)(t298 == ((uint8_t)58ULL));
                                                                                    if (!t299) {
                                                                                        goto gm_lb49;
                                                                                    }
                                                                                    goto gm_lb47;
                                                                                }
gm_lb49:;
                                                                                goto gm_lb46;
                                                                            }
gm_lb47:;
                                                                            gm_l14 = ((uint8_t)1);
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb46:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t300 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t301 = (uint8_t)(t300 == ((uint8_t)59ULL));
                                                                                    if (!t301) {
                                                                                        goto gm_lb52;
                                                                                    }
                                                                                    goto gm_lb51;
                                                                                }
gm_lb52:;
                                                                                {
                                                                                    uint8_t t302 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t303 = (uint8_t)(t302 == ((uint8_t)50ULL));
                                                                                    if (!t303) {
                                                                                        goto gm_lb53;
                                                                                    }
                                                                                    goto gm_lb51;
                                                                                }
gm_lb53:;
                                                                                {
                                                                                    uint8_t t304 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t305 = (uint8_t)(t304 == ((uint8_t)51ULL));
                                                                                    if (!t305) {
                                                                                        goto gm_lb54;
                                                                                    }
                                                                                    goto gm_lb51;
                                                                                }
gm_lb54:;
                                                                                goto gm_lb50;
                                                                            }
gm_lb51:;
                                                                            uint8_t t306 = gm_l3;
                                                                            gm_l14 = t306;
                                                                            gm_l15 = ((uint8_t)1);
                                                                            {
                                                                                {
                                                                                    uint8_t t307 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                                                                                    if (t307) {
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
                                                                                gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 195, 36);
                                                                            }
gm_lb55:;
                                                                            uint8_t t308 = gm_l40;
                                                                            if (t308) {
                                                                                gm_l39 = ((uint8_t)1);
                                                                            } else {
                                                                                void * t309 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                                uint64_t t310 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                                uint64_t t311 = gm_l12;
                                                                                uint64_t t312 = (uintptr_t)((uint64_t)0ULL);
                                                                                uint64_t t313 = (uintptr_t)t311;
                                                                                if (t312 > t313 || t313 > (uintptr_t)t310) gm_trap_slice(t312, t313, t310, gm_src8kcterbt0p7b, 195, 72);
                                                                                uint64_t t314 = ((uintptr_t)t311) - (uintptr_t)((uint64_t)0ULL);
                                                                                gm_b16_8 t315;
                                                                                GM_ST(void *, (uint8_t *)&t315, (void *)(((uint8_t *)t309 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t315 + 8, (uintptr_t)(t314));
                                                                                gm_b16_8 t316 = gm_f_last_line_hk6q5l4(t315);
                                                                                uint8_t t317 = gm_f_all_white_1b9moim(t316);
                                                                                gm_l39 = t317;
                                                                            }
                                                                            uint8_t t318 = gm_l39;
                                                                            gm_l30 = t318;
                                                                            {
                                                                                {
                                                                                    gm_t9qkh0rsooc8d t319 = gm_l26;
                                                                                    uint8_t t320 = GM_LD(uint8_t, (((uint8_t *)&t319) + 0));
                                                                                    uint8_t t321 = (uint8_t)((t320 == ((uint8_t)59ULL)));
                                                                                    if (!t321) {
                                                                                        goto gm_lb59;
                                                                                    }
                                                                                    uint8_t t322 = gm_l30;
                                                                                    if (!t322) {
                                                                                        goto gm_lb59;
                                                                                    }
                                                                                    void * t323 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                                    uint64_t t324 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                                    uint64_t t325 = gm_l13;
                                                                                    uint64_t t326 = (uintptr_t)t325;
                                                                                    uint64_t t327 = (uintptr_t)t324;
                                                                                    if (t326 > t327 || t327 > (uintptr_t)t324) gm_trap_slice(t326, t327, t324, gm_src8kcterbt0p7b, 196, 80);
                                                                                    uint64_t t328 = ((uintptr_t)t324) - (uintptr_t)t325;
                                                                                    gm_b16_8 t329;
                                                                                    GM_ST(void *, (uint8_t *)&t329, (void *)(((uint8_t *)t323 + (uintptr_t)t325 * 1)));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t329 + 8, (uintptr_t)(t328));
                                                                                    gm_t9qkh0rsooc8d t330;
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t330 + 0), ((uint8_t)59ULL));
                                                                                    uint8_t t331 = gm_f_starts_with_non_white_o0cd8c4(t329);
                                                                                    uint8_t t332 = (uint8_t)!t331;
                                                                                    if (!t332) {
                                                                                        goto gm_lb59;
                                                                                    }
                                                                                    gm_l15 = ((uint8_t)0);
                                                                                    goto gm_lb58;
                                                                                }
gm_lb59:;
                                                                            }
gm_lb58:;
                                                                            {
                                                                                {
                                                                                    gm_t9qkh0rsooc8d t333 = gm_l26;
                                                                                    uint8_t t334 = GM_LD(uint8_t, (((uint8_t *)&t333) + 0));
                                                                                    uint8_t t335 = (uint8_t)((t334 == ((uint8_t)59ULL)));
                                                                                    if (!t335) {
                                                                                        goto gm_lb61;
                                                                                    }
                                                                                    gm_t9qkh0rsooc8d t336;
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t336 + 0), ((uint8_t)59ULL));
                                                                                    {
                                                                                        {
                                                                                            uint8_t t337 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                                                            uint8_t t338 = (uint8_t)(t337 == ((uint8_t)3ULL));
                                                                                            if (!t338) {
                                                                                                goto gm_lb63;
                                                                                            }
                                                                                            gm_l41 = ((uint8_t)1);
                                                                                            goto gm_lb62;
                                                                                        }
gm_lb63:;
                                                                                        {
                                                                                            gm_l41 = ((uint8_t)0);
                                                                                            goto gm_lb62;
                                                                                        }
gm_lb64:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 200, 38);
                                                                                    }
gm_lb62:;
                                                                                    uint8_t t339 = gm_l41;
                                                                                    if (!t339) {
                                                                                        goto gm_lb61;
                                                                                    }
                                                                                    uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                    uint8_t t341 = (t340 > ((uint64_t)0ULL));
                                                                                    if (t341) {
                                                                                        void * t342 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                        uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                        uint64_t t344 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                        uint64_t x347 = t344;
                                                                                        uint64_t r345 = (uint64_t)(x347 - ((uint64_t)1ULL)); bool o346 = r345 > x347;
                                                                                        if (o346) gm_trap("integer overflow in `-`", gm_src8kcterbt0p7b, 201, 54);
                                                                                        uint64_t t348 = r345;
                                                                                        if ((uintptr_t)t348 >= (uintptr_t)(t343)) gm_trap_index((uintptr_t)t348, t343, gm_src8kcterbt0p7b, 201, 48);
                                                                                        uint64_t t349 = GM_LD(uint64_t, ((((uint8_t *)t342) + (uintptr_t)t348 * 40) + 8));
                                                                                        uint64_t t350 = gm_l12;
                                                                                        uint8_t t351 = ((t349 == t350));
                                                                                        gm_l42 = t351;
                                                                                    } else {
                                                                                        gm_l42 = ((uint8_t)0);
                                                                                    }
                                                                                    uint8_t t352 = gm_l42;
                                                                                    gm_l14 = t352;
                                                                                    void * t353 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                                                    uint64_t t354 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                                                    uint64_t t355 = gm_l10;
                                                                                    uint64_t r356; bool o357 = __builtin_add_overflow(t355, ((uint64_t)1ULL), &r356);
                                                                                    if (o357) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 202, 41);
                                                                                    uint64_t t358 = r356;
                                                                                    if ((uintptr_t)t358 >= (uintptr_t)(t354)) gm_trap_index((uintptr_t)t358, t354, gm_src8kcterbt0p7b, 202, 36);
                                                                                    uint32_t t359 = GM_LD(uint32_t, (((((uint8_t *)t353) + (uintptr_t)t358 * 48) + 32) + 4));
                                                                                    uint64_t t360 = (uint64_t)t359;
                                                                                    uint64_t t361 = gm_l13;
                                                                                    uint8_t t362 = ((t360 == t361));
                                                                                    gm_l15 = t362;
                                                                                    goto gm_lb60;
                                                                                }
gm_lb61:;
                                                                            }
gm_lb60:;
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb50:;
                                                                    }
                                                                    {
                                                                        {
                                                                            uint8_t t363 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t364 = (uint8_t)(t363 == ((uint8_t)56ULL));
                                                                            if (!t364) {
                                                                                goto gm_lb65;
                                                                            }
                                                                            gm_tf5srh4mp4b3i t365 = gm_l7;
                                                                            uint64_t t366 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                                            gm_tf5srh4mp4b3i t367;
                                                                            GM_ST(uint8_t, (uint8_t *)&t367 + 9, 0);
                                                                            GM_ST(uint16_t, (uint8_t *)&t367 + 10, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&t367 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t367), t366);
                                                                            ((uint8_t *)&t367)[8] = 1;
                                                                            uint8_t t368 = (!gm_eq7mri15hk78(((uint8_t *)&t365), ((uint8_t *)&t367)));
                                                                            gm_l14 = t368;
                                                                            uint8_t t369 = gm_l14;
                                                                            if (t369) {
                                                                                uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                                                gm_tf5srh4mp4b3i t371;
                                                                                GM_ST(uint8_t, (uint8_t *)&t371 + 9, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&t371 + 10, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&t371 + 12, 0);
                                                                                GM_ST(uint64_t, ((uint8_t *)&t371), t370);
                                                                                ((uint8_t *)&t371)[8] = 1;
                                                                                gm_l43 = t371;
                                                                            } else {
                                                                                gm_tf5srh4mp4b3i t372;
                                                                                memset(&t372, 0, sizeof t372);
                                                                                gm_l43 = t372;
                                                                            }
                                                                            gm_tf5srh4mp4b3i t373 = gm_l43;
                                                                            gm_l7 = t373;
                                                                            gm_b16_8 t374 = gm_l1;
                                                                            uint64_t t375 = gm_l10;
                                                                            uint8_t t376 = gm_f_is_label_colon_rkt3ka8(t374, t375);
                                                                            uint8_t t377 = (uint8_t)!t376;
                                                                            if (t377) {
                                                                                gm_l15 = ((uint8_t)0);
                                                                            }
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb65:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t378 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t379 = (uint8_t)(t378 == ((uint8_t)45ULL));
                                                                                    if (!t379) {
                                                                                        goto gm_lb68;
                                                                                    }
                                                                                    goto gm_lb67;
                                                                                }
gm_lb68:;
                                                                                {
                                                                                    uint8_t t380 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t381 = (uint8_t)(t380 == ((uint8_t)47ULL));
                                                                                    if (!t381) {
                                                                                        goto gm_lb69;
                                                                                    }
                                                                                    goto gm_lb67;
                                                                                }
gm_lb69:;
                                                                                goto gm_lb66;
                                                                            }
gm_lb67:;
                                                                            uint8_t t382 = gm_l22;
                                                                            gm_l14 = t382;
                                                                            uint8_t t383 = gm_l22;
                                                                            uint8_t t384 = (uint8_t)!t383;
                                                                            gm_l15 = t384;
                                                                            uint8_t t385 = gm_l22;
                                                                            gm_l3 = t385;
                                                                            goto gm_lb24;
                                                                        }
gm_lb66:;
                                                                        {
                                                                            uint8_t t386 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t387 = (uint8_t)(t386 == ((uint8_t)46ULL));
                                                                            if (!t387) {
                                                                                goto gm_lb70;
                                                                            }
                                                                            uint8_t t388 = gm_l22;
                                                                            uint8_t t389 = (uint8_t)!t388;
                                                                            if (t389) {
                                                                                gm_l15 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_b16_8 t390 = gm_l1;
                                                                                uint64_t t391 = gm_l10;
                                                                                uint64_t r392; bool o393 = __builtin_add_overflow(t391, ((uint64_t)1ULL), &r392);
                                                                                if (o393) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 223, 50);
                                                                                uint64_t t394 = r392;
                                                                                uint8_t t395 = gm_f_type_follows_2br4pnf(t390, t394);
                                                                                if (t395) {
                                                                                    gm_l14 = ((uint8_t)1);
                                                                                    gm_l15 = ((uint8_t)1);
                                                                                    gm_l3 = ((uint8_t)0);
                                                                                } else {
                                                                                    gm_l14 = ((uint8_t)1);
                                                                                }
                                                                            }
                                                                            goto gm_lb24;
                                                                        }
gm_lb70:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t396 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t397 = (uint8_t)(t396 == ((uint8_t)1ULL));
                                                                                    if (!t397) {
                                                                                        goto gm_lb73;
                                                                                    }
                                                                                    goto gm_lb72;
                                                                                }
gm_lb73:;
                                                                                {
                                                                                    uint8_t t398 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t399 = (uint8_t)(t398 == ((uint8_t)7ULL));
                                                                                    if (!t399) {
                                                                                        goto gm_lb74;
                                                                                    }
                                                                                    goto gm_lb72;
                                                                                }
gm_lb74:;
                                                                                {
                                                                                    uint8_t t400 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t401 = (uint8_t)(t400 == ((uint8_t)9ULL));
                                                                                    if (!t401) {
                                                                                        goto gm_lb75;
                                                                                    }
                                                                                    goto gm_lb72;
                                                                                }
gm_lb75:;
                                                                                goto gm_lb71;
                                                                            }
gm_lb72:;
                                                                            uint8_t t402 = gm_l22;
                                                                            uint8_t t403 = (uint8_t)!t402;
                                                                            gm_l15 = t403;
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb71:;
                                                                    }
                                                                    {
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t404 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t405 = (uint8_t)(t404 == ((uint8_t)48ULL));
                                                                                    if (!t405) {
                                                                                        goto gm_lb78;
                                                                                    }
                                                                                    goto gm_lb77;
                                                                                }
gm_lb78:;
                                                                                {
                                                                                    uint8_t t406 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t407 = (uint8_t)(t406 == ((uint8_t)49ULL));
                                                                                    if (!t407) {
                                                                                        goto gm_lb79;
                                                                                    }
                                                                                    goto gm_lb77;
                                                                                }
gm_lb79:;
                                                                                goto gm_lb76;
                                                                            }
gm_lb77:;
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb76:;
                                                                        {
                                                                            uint8_t t408 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t409 = (uint8_t)(t408 == ((uint8_t)53ULL));
                                                                            if (!t409) {
                                                                                goto gm_lb80;
                                                                            }
                                                                            gm_l3 = ((uint8_t)1);
                                                                            goto gm_lb24;
                                                                        }
gm_lb80:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t410 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t411 = (uint8_t)(t410 == ((uint8_t)68ULL));
                                                                                    if (!t411) {
                                                                                        goto gm_lb83;
                                                                                    }
                                                                                    goto gm_lb82;
                                                                                }
gm_lb83:;
                                                                                {
                                                                                    uint8_t t412 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t413 = (uint8_t)(t412 == ((uint8_t)69ULL));
                                                                                    if (!t413) {
                                                                                        goto gm_lb84;
                                                                                    }
                                                                                    goto gm_lb82;
                                                                                }
gm_lb84:;
                                                                                goto gm_lb81;
                                                                            }
gm_lb82:;
                                                                            void * t414 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                            uint64_t t415 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                            uint64_t t416 = gm_l12;
                                                                            uint64_t t417 = gm_l13;
                                                                            uint64_t t418 = (uintptr_t)t416;
                                                                            uint64_t t419 = (uintptr_t)t417;
                                                                            if (t418 > t419 || t419 > (uintptr_t)t415) gm_trap_slice(t418, t419, t415, gm_src8kcterbt0p7b, 239, 29);
                                                                            uint64_t t420 = ((uintptr_t)t417) - (uintptr_t)t416;
                                                                            gm_b16_8 t421;
                                                                            GM_ST(void *, (uint8_t *)&t421, (void *)(((uint8_t *)t414 + (uintptr_t)t416 * 1)));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t421 + 8, (uintptr_t)(t420));
                                                                            gm_l31 = t421;
                                                                            {
                                                                                {
                                                                                    gm_b16_8 t422 = gm_l31;
                                                                                    gm_b16_8 t423;
                                                                                    GM_ST(void *, (uint8_t *)&t423, (void *)(gm_sm7emfdvcb7c2));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t423 + 8, (uintptr_t)(2));
                                                                                    uint8_t t424 = gm_f_contains_gkki4kq(t422, t423);
                                                                                    uint8_t t425 = (uint8_t)!t424;
                                                                                    if (!t425) {
                                                                                        goto gm_lb86;
                                                                                    }
                                                                                    gm_b16_8 t426 = gm_l31;
                                                                                    gm_tf5srh4mp4b3i t427 = gm_f_index_of_hdeg351(t426, ((uint8_t)10ULL));
                                                                                    gm_l45 = t427;
                                                                                    {
                                                                                        {
                                                                                            uint8_t t428 = (uint8_t)((((uint8_t *)&gm_l45))[8] != 0);
                                                                                            if (t428) {
                                                                                                goto gm_lb88;
                                                                                            }
                                                                                            gm_l44 = ((uint8_t)1);
                                                                                            goto gm_lb87;
                                                                                        }
gm_lb88:;
                                                                                        {
                                                                                            gm_l44 = ((uint8_t)0);
                                                                                            goto gm_lb87;
                                                                                        }
gm_lb89:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 240, 57);
                                                                                    }
gm_lb87:;
                                                                                    uint8_t t429 = gm_l44;
                                                                                    if (!t429) {
                                                                                        goto gm_lb86;
                                                                                    }
                                                                                    gm_t9qkh0rsooc8d t430 = gm_l26;
                                                                                    gm_b16_8 t431 = gm_f_punct_text_ov4r40u(t430);
                                                                                    gm_l19 = t431;
                                                                                    goto gm_lb85;
                                                                                }
gm_lb86:;
                                                                            }
gm_lb85:;
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb81:;
                                                                    }
                                                                    {
                                                                        {
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb90:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 143, 26);
                                                                    }
                                                                }
gm_lb24:;
                                                            }
                                                            {
                                                                goto gm_lb11;
                                                            }
                                                        }
gm_lb23:;
                                                    }
                                                    {
                                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 134, 9);
                                                    }
                                                }
gm_lb11:;
                                            }
                                            {
                                                uint64_t t432 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                                uint8_t t433 = ((t432 == ((uint64_t)0ULL)));
                                                if (t433) {
                                                    void * t434 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                    uint64_t t435 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                    uint64_t t436 = gm_l12;
                                                    uint64_t t437 = gm_l13;
                                                    uint64_t t438 = (uintptr_t)t436;
                                                    uint64_t t439 = (uintptr_t)t437;
                                                    if (t438 > t439 || t439 > (uintptr_t)t435) gm_trap_slice(t438, t439, t435, gm_src8kcterbt0p7b, 246, 33);
                                                    uint64_t t440 = ((uintptr_t)t437) - (uintptr_t)t436;
                                                    gm_b16_8 t441;
                                                    GM_ST(void *, (uint8_t *)&t441, (void *)(((uint8_t *)t434 + (uintptr_t)t436 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t441 + 8, (uintptr_t)(t440));
                                                    gm_l19 = t441;
                                                }
                                                void * t442 = (void *)((uint8_t *)&F.l2);
                                                uint64_t t443 = gm_l12;
                                                uint64_t t444 = gm_l13;
                                                gm_b16_8 t445 = gm_l19;
                                                uint8_t t446 = gm_l14;
                                                uint8_t t447 = gm_l15;
                                                uint8_t t448 = gm_l16;
                                                uint8_t t449 = gm_l17;
                                                uint8_t t450 = gm_l18;
                                                gm_t88jm1dgsmkjs t451;
                                                GM_ST(uint8_t, (uint8_t *)&t451 + 37, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t451 + 38, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t451 + 0), t443);
                                                GM_ST(uint64_t, ((uint8_t *)&t451 + 8), t444);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t451 + 16), t445);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 32), t446);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 33), t447);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 34), t448);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 35), t449);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 36), t450);
                                                gm_b0_1 t452 = gm_f_push_n6hbl90((void *)NULL, cx, NULL, t442, &t451);
                                                if (gm_unw.kind) {
                                                    goto gm_ld92_2;
                                                }
                                                uint64_t t453 = gm_l10;
                                                gm_tf5srh4mp4b3i t454;
                                                GM_ST(uint8_t, (uint8_t *)&t454 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t454 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t454 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t454), t453);
                                                ((uint8_t *)&t454)[8] = 1;
                                                gm_l4 = t454;
                                                goto gm_lb5;
                                            }
                                        }
gm_lb6:;
                                    }
                                    {
                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 113, 5);
                                    }
                                }
gm_lb5:;
                            }
gm_lb4:;
                        }
                        {
                            uint64_t t455 = gm_l9;
                            uint64_t t456 = (uint64_t)((uint64_t)t455 + (uint64_t)((uint64_t)1ULL));
                            gm_l9 = t456;
                        }
                    }
                }
gm_lb2:;
            }
            {
                memmove(((uint8_t *)&gm_l32), ((uint8_t *)&F.l2), 40);
            }
        }
        {
            void * t458 = (void *)((uint8_t *)&F.l6);
            gm_f_deinit_d5p9g61(t458);
        }
        {
            void * t460 = (void *)((uint8_t *)&F.l5);
            gm_f_deinit_00kfno3(t460);
        }
        goto gm_ls461;
gm_ld92_2:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t463 = (void *)((uint8_t *)&F.l6);
            gm_f_deinit_d5p9g61(t463);
            gm_unw = gm_saved;
        }
gm_ld92_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t465 = (void *)((uint8_t *)&F.l5);
            gm_f_deinit_00kfno3(t465);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls461:;
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l32), 40);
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
__attribute__((aligned(4))) void gm_f_classify_e96658j_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_classify_e96658j F;
    gm_b16_8 gm_l0; /* src */
    gm_b16_8 gm_l1; /* toks */
    uint8_t gm_l3; /* ends */
    gm_tf5srh4mp4b3i gm_l4; /* prev */
    gm_tf5srh4mp4b3i gm_l7; /* colon_at */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    uint64_t gm_l12; /* lo */
    uint64_t gm_l13; /* hi */
    uint8_t gm_l14; /* tb */
    uint8_t gm_l15; /* ta */
    uint8_t gm_l16; /* open */
    uint8_t gm_l17; /* close */
    uint8_t gm_l18; /* match_body */
    gm_b16_8 gm_l19; /* txt */
    uint64_t gm_l20; /* p */
    gm_t3fcbuehh3bs2 gm_l21; /* prev_kind */
    uint8_t gm_l22; /* operand_before */
    uint64_t gm_l23; /* c */
    gm_b16_8 gm_l24; /* s */
    gm_t9qkh0rsooc8d gm_l25; /* k */
    gm_t9qkh0rsooc8d gm_l26; /* p */
    uint8_t gm_l27; /* attr */
    gm_tk0j6u2miomub gm_l28; /* popped */
    gm_t553jgmqd1tlr gm_l29; /* o */
    uint8_t gm_l30; /* starts_line */
    gm_b16_8 gm_l31; /* word */
    GM_STACK_CHECK(&F, 2839u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij gm_l32;
    uint8_t gm_l33;
    uint8_t gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    uint8_t gm_l41;
    uint8_t gm_l42;
    gm_tf5srh4mp4b3i gm_l43;
    uint8_t gm_l44;
    gm_tf5srh4mp4b3i gm_l45;
    {
        {
            {
                gm_trqfvmjtt4sij t93;
                gm_f_list_hcibotv_s8bq5vr((void *)&t93, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t93;
                gm_l3 = ((uint8_t)0);
                gm_tf5srh4mp4b3i t94;
                memset(&t94, 0, sizeof t94);
                gm_l4 = t94;
                gm_trqfvmjtt4sij t95;
                gm_f_list_hngjb9i_s8bq5vr((void *)&t95, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t95;
                gm_trqfvmjtt4sij t96;
                gm_f_list_5dhgg4i_s8bq5vr((void *)&t96, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld92_1;
                }
                F.l6 = t96;
                gm_tf5srh4mp4b3i t97;
                memset(&t97, 0, sizeof t97);
                gm_l7 = t97;
                gm_l9 = ((uint64_t)0ULL);
                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                gm_l8 = t98;
                {
                    for (;;) {
                        {
                            uint64_t t99 = gm_l9;
                            uint64_t t100 = gm_l8;
                            uint8_t t101 = (t99 < t100);
                            if (!t101) {
                                goto gm_lb2;
                            }
                            {
                                {
                                    {
                                        {
                                            {
                                                uint64_t t102 = gm_l9;
                                                gm_l10 = t102;
                                                void * t103 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                uint64_t t105 = gm_l10;
                                                memmove(((uint8_t *)&F.l11), (((uint8_t *)t103) + (uintptr_t)t105 * 48), 48);
                                                uint32_t t106 = GM_LD(uint32_t, ((((uint8_t *)&F.l11) + 32) + 4));
                                                uint64_t t107 = (uint64_t)t106;
                                                gm_l12 = t107;
                                                uint32_t t108 = GM_LD(uint32_t, ((((uint8_t *)&F.l11) + 32) + 8));
                                                uint64_t t109 = (uint64_t)t108;
                                                gm_l13 = t109;
                                                gm_l14 = ((uint8_t)0);
                                                gm_l15 = ((uint8_t)0);
                                                gm_l16 = ((uint8_t)0);
                                                gm_l17 = ((uint8_t)0);
                                                gm_l18 = ((uint8_t)0);
                                                gm_b16_8 t110;
                                                GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sr4qbrk6tlgaa));
                                                GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(0));
                                                gm_l19 = t110;
                                                {
                                                    {
                                                        uint8_t t111 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                                                        if (!t111) {
                                                            goto gm_lb8;
                                                        }
                                                        uint64_t t112 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                                                        gm_l20 = t112;
                                                        void * t113 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                        uint64_t t115 = gm_l20;
                                                        if ((uintptr_t)t115 >= (uintptr_t)(t114)) gm_trap_index((uintptr_t)t115, t114, gm_src8kcterbt0p7b, 123, 38);
                                                        memmove(((uint8_t *)&gm_l21), (((uint8_t *)t113) + (uintptr_t)t115 * 48), 32);
                                                        goto gm_lb7;
                                                    }
gm_lb8:;
                                                    GM_ST(uint8_t, (uint8_t *)&gm_l21 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&gm_l21 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&gm_l21 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l21 + 8, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l21 + 16, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l21 + 24, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&gm_l21 + 0), ((uint8_t)9ULL));
                                                }
gm_lb7:;
                                                uint8_t t116 = gm_l3;
                                                if (t116) {
                                                    gm_t9qkh0rsooc8d t117;
                                                    GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)67ULL));
                                                    uint8_t t118 = gm_f_is_punct_hnuckjb(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l21)), t117);
                                                    uint8_t t119 = (uint8_t)!t118;
                                                    gm_l33 = t119;
                                                } else {
                                                    gm_l33 = ((uint8_t)0);
                                                }
                                                uint8_t t120 = gm_l33;
                                                gm_l22 = t120;
                                                gm_t9qkh0rsooc8d t121;
                                                GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)58ULL));
                                                gm_t9qkh0rsooc8d t122;
                                                GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)57ULL));
                                                gm_t9qkh0rsooc8d t123;
                                                GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)66ULL));
                                                gm_t9qkh0rsooc8d t124;
                                                GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)67ULL));
                                                gm_t9qkh0rsooc8d t125;
                                                GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)60ULL));
                                                gm_t9qkh0rsooc8d t126;
                                                GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)22ULL));
                                                gm_t9qkh0rsooc8d t127;
                                                GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)54ULL));
                                                gm_t9qkh0rsooc8d t128;
                                                GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)55ULL));
                                                gm_t3fcbuehh3bs2 t129;
                                                GM_ST(uint8_t, (uint8_t *)&t129 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t129 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t129 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t129 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t129 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t129 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t129 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t129 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t129 + 8), t121);
                                                gm_t3fcbuehh3bs2 t130;
                                                GM_ST(uint8_t, (uint8_t *)&t130 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t130 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t130 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t130 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t130 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t130 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t130 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t130 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t130 + 8), t122);
                                                gm_t3fcbuehh3bs2 t131;
                                                GM_ST(uint8_t, (uint8_t *)&t131 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t131 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t131 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t131 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t131 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t131 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t131 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t131 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t131 + 8), t123);
                                                gm_t3fcbuehh3bs2 t132;
                                                GM_ST(uint8_t, (uint8_t *)&t132 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t132 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t132 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t132 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t132 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t132 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t132 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t132 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t132 + 8), t124);
                                                gm_t3fcbuehh3bs2 t133;
                                                GM_ST(uint8_t, (uint8_t *)&t133 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t133 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t133 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t133 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t133 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t133 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t133 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t133 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t133 + 8), t125);
                                                gm_t3fcbuehh3bs2 t134;
                                                GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t134 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t134 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t134 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t134 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t134 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t134 + 8), t126);
                                                gm_t3fcbuehh3bs2 t135;
                                                GM_ST(uint8_t, (uint8_t *)&t135 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t135 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t135 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t135 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t135 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t135 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t135 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 8), t127);
                                                gm_t3fcbuehh3bs2 t136;
                                                GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t136 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t136 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t136 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t136 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t136 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t136 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t136 + 8), t128);
                                                gm_tstqsiik3hhv3 t137;
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 0), t129);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 32), t130);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 64), t131);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 96), t132);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 128), t133);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 160), t134);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 192), t135);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 224), t136);
                                                gm_t3fcbuehh3bs2 t138 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l11));
                                                uint8_t t139 = 0;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 0, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 32, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 64, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 96, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 128, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 160, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 192, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 224, ((uint8_t *)&t138))) t139 = 1;
                                                uint8_t t140 = (uint8_t)(t139);
                                                if (t140) {
                                                    gm_tf5srh4mp4b3i t141;
                                                    memset(&t141, 0, sizeof t141);
                                                    gm_l7 = t141;
                                                }
                                            }
                                            {
                                                gm_t9qkh0rsooc8d t142;
                                                GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)63ULL));
                                                gm_t9qkh0rsooc8d t143;
                                                GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)65ULL));
                                                gm_t3fcbuehh3bs2 t144;
                                                GM_ST(uint8_t, (uint8_t *)&t144 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t144 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t144 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t144 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t144 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t144 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t144 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t144 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t144 + 8), t142);
                                                gm_t3fcbuehh3bs2 t145;
                                                GM_ST(uint8_t, (uint8_t *)&t145 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t145 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t145 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t145 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t145 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t145 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t145 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t145 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t145 + 8), t143);
                                                gm_t23tohc57ebhi t146;
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t146 + 0), t144);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t146 + 32), t145);
                                                gm_t3fcbuehh3bs2 t147 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l11));
                                                uint8_t t148 = 0;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t146) + 0, ((uint8_t *)&t147))) t148 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t146) + 32, ((uint8_t *)&t147))) t148 = 1;
                                                uint8_t t149 = (uint8_t)(t148);
                                                if (t149) {
                                                    {
                                                        {
                                                            uint8_t t150 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
                                                            if (!t150) {
                                                                goto gm_lb10;
                                                            }
                                                            uint64_t t151 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                                                            gm_l23 = t151;
                                                            uint64_t t152 = gm_l23;
                                                            uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                            uint8_t t154 = (t152 >= t153);
                                                            if (!t154) {
                                                                goto gm_lb10;
                                                            }
                                                            gm_tf5srh4mp4b3i t155;
                                                            memset(&t155, 0, sizeof t155);
                                                            gm_l7 = t155;
                                                            goto gm_lb9;
                                                        }
gm_lb10:;
                                                    }
gm_lb9:;
                                                }
                                                {
                                                    {
                                                        {
                                                            uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                            uint8_t t157 = (uint8_t)(t156 == ((uint8_t)9ULL));
                                                            if (!t157) {
                                                                goto gm_lb12;
                                                            }
                                                            goto gm_lb2;
                                                        }
gm_lb12:;
                                                        {
                                                            uint8_t t158 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                            uint8_t t159 = (uint8_t)(t158 == ((uint8_t)0ULL));
                                                            if (!t159) {
                                                                goto gm_lb13;
                                                            }
                                                            gm_b16_8 t160 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 8));
                                                            gm_l24 = t160;
                                                            gm_b16_8 t161 = gm_l24;
                                                            gm_b16_8 t162;
                                                            GM_ST(void *, (uint8_t *)&t162, (void *)(gm_stugmrojdno85));
                                                            GM_ST(uintptr_t, (uint8_t *)&t162 + 8, (uintptr_t)(5));
                                                            uint8_t t163 = (!gm_eq0iqiubfm7e(((uint8_t *)&t161), ((uint8_t *)&t162)));
                                                            gm_l3 = t163;
                                                            goto gm_lb11;
                                                        }
gm_lb13:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t165 = (uint8_t)(t164 == ((uint8_t)1ULL));
                                                                    if (!t165) {
                                                                        goto gm_lb16;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb16:;
                                                                {
                                                                    uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t167 = (uint8_t)(t166 == ((uint8_t)3ULL));
                                                                    if (!t167) {
                                                                        goto gm_lb17;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb17:;
                                                                {
                                                                    uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t169 = (uint8_t)(t168 == ((uint8_t)4ULL));
                                                                    if (!t169) {
                                                                        goto gm_lb18;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb18:;
                                                                {
                                                                    uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t171 = (uint8_t)(t170 == ((uint8_t)5ULL));
                                                                    if (!t171) {
                                                                        goto gm_lb19;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb19:;
                                                                {
                                                                    uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t173 = (uint8_t)(t172 == ((uint8_t)6ULL));
                                                                    if (!t173) {
                                                                        goto gm_lb20;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb20:;
                                                                goto gm_lb14;
                                                            }
gm_lb15:;
                                                            gm_l3 = ((uint8_t)1);
                                                            goto gm_lb11;
                                                        }
gm_lb14:;
                                                        {
                                                            uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                            uint8_t t175 = (uint8_t)(t174 == ((uint8_t)7ULL));
                                                            if (!t175) {
                                                                goto gm_lb21;
                                                            }
                                                            gm_l3 = ((uint8_t)0);
                                                            goto gm_lb11;
                                                        }
gm_lb21:;
                                                        {
                                                            uint8_t t176 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                            uint8_t t177 = (uint8_t)(t176 == ((uint8_t)2ULL));
                                                            if (!t177) {
                                                                goto gm_lb22;
                                                            }
                                                            gm_t9qkh0rsooc8d t178 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l11) + 8));
                                                            gm_l25 = t178;
                                                            gm_t9qkh0rsooc8d t179 = gm_l25;
                                                            uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)&t179) + 0));
                                                            uint8_t t181 = (uint8_t)((t180 == ((uint8_t)17ULL)));
                                                            gm_t9qkh0rsooc8d t182;
                                                            GM_ST(uint8_t, ((uint8_t *)&t182 + 0), ((uint8_t)17ULL));
                                                            if (t181) {
                                                                void * t183 = (void *)((uint8_t *)&F.l6);
                                                                uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                                gm_b0_1 t185 = gm_f_push_ucgmlo2_s8bq5vr((void *)NULL, cx, NULL, t183, t184);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ld92_2;
                                                                }
                                                            }
                                                            gm_t9qkh0rsooc8d t186 = gm_l25;
                                                            gm_t9qkh0rsooc8d t187;
                                                            GM_ST(uint8_t, ((uint8_t *)&t187 + 0), ((uint8_t)25ULL));
                                                            gm_t9qkh0rsooc8d t188;
                                                            GM_ST(uint8_t, ((uint8_t *)&t188 + 0), ((uint8_t)10ULL));
                                                            gm_t9qkh0rsooc8d t189;
                                                            GM_ST(uint8_t, ((uint8_t *)&t189 + 0), ((uint8_t)19ULL));
                                                            gm_tk22flr9mh3ql t190;
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t190 + 0), t187);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t190 + 1), t188);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t190 + 2), t189);
                                                            uint8_t t191 = 0;
                                                            if (gm_eq2ceic3f8rp(((uint8_t *)&t190) + 0, ((uint8_t *)&t186))) t191 = 1;
                                                            if (gm_eq2ceic3f8rp(((uint8_t *)&t190) + 1, ((uint8_t *)&t186))) t191 = 1;
                                                            if (gm_eq2ceic3f8rp(((uint8_t *)&t190) + 2, ((uint8_t *)&t186))) t191 = 1;
                                                            uint8_t t192 = (uint8_t)(t191);
                                                            gm_l3 = t192;
                                                            goto gm_lb11;
                                                        }
gm_lb22:;
                                                    }
                                                    {
                                                        {
                                                            {
                                                                uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                uint8_t t194 = (uint8_t)(t193 == ((uint8_t)8ULL));
                                                                if (!t194) {
                                                                    goto gm_lb23;
                                                                }
                                                                gm_t9qkh0rsooc8d t195 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l11) + 8));
                                                                gm_l26 = t195;
                                                                {
                                                                    {
                                                                        {
                                                                            uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t197 = (uint8_t)(t196 == ((uint8_t)62ULL));
                                                                            if (!t197) {
                                                                                goto gm_lb25;
                                                                            }
                                                                            uint8_t t198 = gm_l3;
                                                                            if (t198) {
                                                                                gm_l36 = ((uint8_t)1);
                                                                            } else {
                                                                                uint8_t t199 = gm_f_tight_paren_prev_p7h76um(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l21)));
                                                                                gm_l36 = t199;
                                                                            }
                                                                            uint8_t t200 = gm_l36;
                                                                            if (t200) {
                                                                                gm_l35 = ((uint8_t)1);
                                                                            } else {
                                                                                {
                                                                                    {
                                                                                        uint8_t t201 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                                                        uint8_t t202 = (uint8_t)(t201 == ((uint8_t)7ULL));
                                                                                        if (!t202) {
                                                                                            goto gm_lb27;
                                                                                        }
                                                                                        gm_l37 = ((uint8_t)1);
                                                                                        goto gm_lb26;
                                                                                    }
gm_lb27:;
                                                                                    {
                                                                                        uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                                                        uint8_t t204 = (uint8_t)(t203 == ((uint8_t)6ULL));
                                                                                        if (!t204) {
                                                                                            goto gm_lb28;
                                                                                        }
                                                                                        gm_l37 = ((uint8_t)1);
                                                                                        goto gm_lb26;
                                                                                    }
gm_lb28:;
                                                                                    {
                                                                                        gm_l37 = ((uint8_t)0);
                                                                                        goto gm_lb26;
                                                                                    }
gm_lb29:;
                                                                                    gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 145, 65);
                                                                                }
gm_lb26:;
                                                                                uint8_t t205 = gm_l37;
                                                                                gm_l35 = t205;
                                                                            }
                                                                            uint8_t t206 = gm_l35;
                                                                            if (t206) {
                                                                                gm_l34 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_t9qkh0rsooc8d t207;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)46ULL));
                                                                                uint8_t t208 = gm_f_is_punct_hnuckjb(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l21)), t207);
                                                                                gm_l34 = t208;
                                                                            }
                                                                            uint8_t t209 = gm_l34;
                                                                            gm_l14 = t209;
                                                                            gm_l15 = ((uint8_t)1);
                                                                            gm_l16 = ((uint8_t)1);
                                                                            {
                                                                                {
                                                                                    uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                                                    uint8_t t211 = (uint8_t)(t210 == ((uint8_t)7ULL));
                                                                                    if (!t211) {
                                                                                        goto gm_lb31;
                                                                                    }
                                                                                    gm_l27 = ((uint8_t)1);
                                                                                    goto gm_lb30;
                                                                                }
gm_lb31:;
                                                                                {
                                                                                    gm_l27 = ((uint8_t)0);
                                                                                    goto gm_lb30;
                                                                                }
gm_lb32:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 148, 29);
                                                                            }
gm_lb30:;
                                                                            void * t212 = (void *)((uint8_t *)&F.l5);
                                                                            uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                            uint8_t t214 = gm_l27;
                                                                            gm_t553jgmqd1tlr t215;
                                                                            GM_ST(uint16_t, (uint8_t *)&t215 + 10, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&t215 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t215 + 0), t213);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t215 + 8), ((uint8_t)0));
                                                                            GM_ST(uint8_t, ((uint8_t *)&t215 + 9), t214);
                                                                            gm_b0_1 t216 = gm_f_push_0uvdq16_s8bq5vr((void *)NULL, cx, NULL, t212, t215);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ld92_2;
                                                                            }
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb25:;
                                                                        {
                                                                            uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t218 = (uint8_t)(t217 == ((uint8_t)64ULL));
                                                                            if (!t218) {
                                                                                goto gm_lb33;
                                                                            }
                                                                            uint8_t t219 = gm_l3;
                                                                            gm_l14 = t219;
                                                                            gm_l15 = ((uint8_t)1);
                                                                            gm_l16 = ((uint8_t)1);
                                                                            void * t220 = (void *)((uint8_t *)&F.l5);
                                                                            uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                            uint8_t t222 = gm_l3;
                                                                            uint8_t t223 = (uint8_t)!t222;
                                                                            gm_t553jgmqd1tlr t224;
                                                                            GM_ST(uint16_t, (uint8_t *)&t224 + 10, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&t224 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t224 + 0), t221);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t224 + 8), t223);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t224 + 9), ((uint8_t)0));
                                                                            gm_b0_1 t225 = gm_f_push_0uvdq16_s8bq5vr((void *)NULL, cx, NULL, t220, t224);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ld92_2;
                                                                            }
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb33:;
                                                                    }
                                                                    {
                                                                        {
                                                                            uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t227 = (uint8_t)(t226 == ((uint8_t)66ULL));
                                                                            if (!t227) {
                                                                                goto gm_lb34;
                                                                            }
                                                                            {
                                                                                {
                                                                                    uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                                                    uint8_t t229 = (t228 > ((uint64_t)0ULL));
                                                                                    if (!t229) {
                                                                                        goto gm_lb36;
                                                                                    }
                                                                                    void * t230 = GM_LD(void *, ((uint8_t *)&F.l6));
                                                                                    uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                                                    uint64_t t232 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                                                    uint64_t x235 = t232;
                                                                                    uint64_t r233 = (uint64_t)(x235 - ((uint64_t)1ULL)); bool o234 = r233 > x235;
                                                                                    if (o234) gm_trap("integer overflow in `-`", gm_src8kcterbt0p7b, 160, 68);
                                                                                    uint64_t t236 = r233;
                                                                                    if ((uintptr_t)t236 >= (uintptr_t)(t231)) gm_trap_index((uintptr_t)t236, t231, gm_src8kcterbt0p7b, 160, 52);
                                                                                    uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)t230) + (uintptr_t)t236 * 8));
                                                                                    uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                                                    uint8_t t239 = ((t237 == t238));
                                                                                    if (!t239) {
                                                                                        goto gm_lb36;
                                                                                    }
                                                                                    void * t240 = (void *)((uint8_t *)&F.l6);
                                                                                    gm_tf5srh4mp4b3i t241 = gm_f_pop_j4rpvm5(t240);
                                                                                    gm_l18 = ((uint8_t)1);
                                                                                    goto gm_lb35;
                                                                                }
gm_lb36:;
                                                                            }
gm_lb35:;
                                                                            gm_b16_8 t242 = gm_l0;
                                                                            gm_b16_8 t243 = gm_l1;
                                                                            uint64_t t244 = gm_l10;
                                                                            uint8_t t245 = gm_f_adjacent_close_065uhgl(t242, t243, t244);
                                                                            gm_l15 = t245;
                                                                            gm_l16 = ((uint8_t)1);
                                                                            void * t246 = (void *)((uint8_t *)&F.l5);
                                                                            uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                            gm_t553jgmqd1tlr t248;
                                                                            GM_ST(uint16_t, (uint8_t *)&t248 + 10, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&t248 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t248 + 0), t247);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t248 + 8), ((uint8_t)0));
                                                                            GM_ST(uint8_t, ((uint8_t *)&t248 + 9), ((uint8_t)0));
                                                                            gm_b0_1 t249 = gm_f_push_0uvdq16_s8bq5vr((void *)NULL, cx, NULL, t246, t248);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ld92_2;
                                                                            }
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb34:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t250 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t251 = (uint8_t)(t250 == ((uint8_t)63ULL));
                                                                                    if (!t251) {
                                                                                        goto gm_lb39;
                                                                                    }
                                                                                    goto gm_lb38;
                                                                                }
gm_lb39:;
                                                                                {
                                                                                    uint8_t t252 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t253 = (uint8_t)(t252 == ((uint8_t)65ULL));
                                                                                    if (!t253) {
                                                                                        goto gm_lb40;
                                                                                    }
                                                                                    goto gm_lb38;
                                                                                }
gm_lb40:;
                                                                                {
                                                                                    uint8_t t254 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t255 = (uint8_t)(t254 == ((uint8_t)67ULL));
                                                                                    if (!t255) {
                                                                                        goto gm_lb41;
                                                                                    }
                                                                                    goto gm_lb38;
                                                                                }
gm_lb41:;
                                                                                goto gm_lb37;
                                                                            }
gm_lb38:;
                                                                            gm_l17 = ((uint8_t)1);
                                                                            gm_l14 = ((uint8_t)1);
                                                                            void * t256 = (void *)((uint8_t *)&F.l5);
                                                                            gm_f_pop_u3dhp9e((void *)&gm_l28, t256);
                                                                            gm_l3 = ((uint8_t)1);
                                                                            {
                                                                                {
                                                                                    uint8_t t257 = (uint8_t)((((uint8_t *)&gm_l28))[16] != 0);
                                                                                    if (!t257) {
                                                                                        goto gm_lb43;
                                                                                    }
                                                                                    gm_t553jgmqd1tlr t258 = GM_LD(gm_t553jgmqd1tlr, ((uint8_t *)&gm_l28));
                                                                                    gm_l29 = t258;
                                                                                    uint8_t t259 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 9));
                                                                                    uint8_t t260 = (uint8_t)!t259;
                                                                                    gm_l3 = t260;
                                                                                    {
                                                                                        {
                                                                                            gm_t9qkh0rsooc8d t261 = gm_l26;
                                                                                            uint8_t t262 = GM_LD(uint8_t, (((uint8_t *)&t261) + 0));
                                                                                            uint8_t t263 = (uint8_t)((t262 == ((uint8_t)65ULL)));
                                                                                            if (!t263) {
                                                                                                goto gm_lb45;
                                                                                            }
                                                                                            uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 8));
                                                                                            if (!t264) {
                                                                                                goto gm_lb45;
                                                                                            }
                                                                                            gm_b16_8 t265 = gm_l1;
                                                                                            uint64_t t266 = gm_l10;
                                                                                            uint64_t r267; bool o268 = __builtin_add_overflow(t266, ((uint64_t)1ULL), &r267);
                                                                                            if (o268) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 176, 100);
                                                                                            uint64_t t269 = r267;
                                                                                            gm_t9qkh0rsooc8d t270;
                                                                                            GM_ST(uint8_t, ((uint8_t *)&t270 + 0), ((uint8_t)65ULL));
                                                                                            gm_t3fcbuehh3bs2 t271;
                                                                                            gm_f_kind_at_lviicpm((void *)&t271, t265, t269);
                                                                                            uint8_t t272 = gm_f_starts_type_after_bracke_9p8imef(&t271);
                                                                                            if (!t272) {
                                                                                                goto gm_lb45;
                                                                                            }
                                                                                            gm_l15 = ((uint8_t)1);
                                                                                            gm_l3 = ((uint8_t)0);
                                                                                            goto gm_lb44;
                                                                                        }
gm_lb45:;
                                                                                    }
gm_lb44:;
                                                                                    gm_t9qkh0rsooc8d t273 = gm_l26;
                                                                                    uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)&t273) + 0));
                                                                                    uint8_t t275 = (uint8_t)((t274 == ((uint8_t)67ULL)));
                                                                                    gm_t9qkh0rsooc8d t276;
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t276 + 0), ((uint8_t)67ULL));
                                                                                    if (t275) {
                                                                                        uint64_t t277 = GM_LD(uint64_t, ((uint8_t *)&gm_l29));
                                                                                        uint64_t r278; bool o279 = __builtin_add_overflow(t277, ((uint64_t)1ULL), &r278);
                                                                                        if (o279) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 181, 34);
                                                                                        uint64_t t280 = r278;
                                                                                        uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                        uint8_t t282 = ((t280 == t281));
                                                                                        if (t282) {
                                                                                            void * t283 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                                            uint64_t t284 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                                            void * t285 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                            uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                            uint64_t t287 = GM_LD(uint64_t, ((uint8_t *)&gm_l29));
                                                                                            if ((uintptr_t)t287 >= (uintptr_t)(t286)) gm_trap_index((uintptr_t)t287, t286, gm_src8kcterbt0p7b, 181, 76);
                                                                                            uint64_t t288 = GM_LD(uint64_t, ((((uint8_t *)t285) + (uintptr_t)t287 * 40) + 8));
                                                                                            uint64_t t289 = gm_l12;
                                                                                            uint64_t t290 = (uintptr_t)t288;
                                                                                            uint64_t t291 = (uintptr_t)t289;
                                                                                            if (t290 > t291 || t291 > (uintptr_t)t284) gm_trap_slice(t290, t291, t284, gm_src8kcterbt0p7b, 181, 72);
                                                                                            uint64_t t292 = ((uintptr_t)t289) - (uintptr_t)t288;
                                                                                            gm_b16_8 t293;
                                                                                            GM_ST(void *, (uint8_t *)&t293, (void *)(((uint8_t *)t283 + (uintptr_t)t288 * 1)));
                                                                                            GM_ST(uintptr_t, (uint8_t *)&t293 + 8, (uintptr_t)(t292));
                                                                                            uint8_t t294 = gm_f_all_white_1b9moim(t293);
                                                                                            gm_l38 = t294;
                                                                                        } else {
                                                                                            gm_l38 = ((uint8_t)0);
                                                                                        }
                                                                                        uint8_t t295 = gm_l38;
                                                                                        gm_l14 = t295;
                                                                                    }
                                                                                    goto gm_lb42;
                                                                                }
gm_lb43:;
                                                                            }
gm_lb42:;
                                                                            goto gm_lb24;
                                                                        }
gm_lb37:;
                                                                    }
                                                                    {
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t296 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t297 = (uint8_t)(t296 == ((uint8_t)57ULL));
                                                                                    if (!t297) {
                                                                                        goto gm_lb48;
                                                                                    }
                                                                                    goto gm_lb47;
                                                                                }
gm_lb48:;
                                                                                {
                                                                                    uint8_t t298 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t299 = (uint8_t)(t298 == ((uint8_t)58ULL));
                                                                                    if (!t299) {
                                                                                        goto gm_lb49;
                                                                                    }
                                                                                    goto gm_lb47;
                                                                                }
gm_lb49:;
                                                                                goto gm_lb46;
                                                                            }
gm_lb47:;
                                                                            gm_l14 = ((uint8_t)1);
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb46:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t300 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t301 = (uint8_t)(t300 == ((uint8_t)59ULL));
                                                                                    if (!t301) {
                                                                                        goto gm_lb52;
                                                                                    }
                                                                                    goto gm_lb51;
                                                                                }
gm_lb52:;
                                                                                {
                                                                                    uint8_t t302 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t303 = (uint8_t)(t302 == ((uint8_t)50ULL));
                                                                                    if (!t303) {
                                                                                        goto gm_lb53;
                                                                                    }
                                                                                    goto gm_lb51;
                                                                                }
gm_lb53:;
                                                                                {
                                                                                    uint8_t t304 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t305 = (uint8_t)(t304 == ((uint8_t)51ULL));
                                                                                    if (!t305) {
                                                                                        goto gm_lb54;
                                                                                    }
                                                                                    goto gm_lb51;
                                                                                }
gm_lb54:;
                                                                                goto gm_lb50;
                                                                            }
gm_lb51:;
                                                                            uint8_t t306 = gm_l3;
                                                                            gm_l14 = t306;
                                                                            gm_l15 = ((uint8_t)1);
                                                                            {
                                                                                {
                                                                                    uint8_t t307 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                                                                                    if (t307) {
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
                                                                                gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 195, 36);
                                                                            }
gm_lb55:;
                                                                            uint8_t t308 = gm_l40;
                                                                            if (t308) {
                                                                                gm_l39 = ((uint8_t)1);
                                                                            } else {
                                                                                void * t309 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                                uint64_t t310 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                                uint64_t t311 = gm_l12;
                                                                                uint64_t t312 = (uintptr_t)((uint64_t)0ULL);
                                                                                uint64_t t313 = (uintptr_t)t311;
                                                                                if (t312 > t313 || t313 > (uintptr_t)t310) gm_trap_slice(t312, t313, t310, gm_src8kcterbt0p7b, 195, 72);
                                                                                uint64_t t314 = ((uintptr_t)t311) - (uintptr_t)((uint64_t)0ULL);
                                                                                gm_b16_8 t315;
                                                                                GM_ST(void *, (uint8_t *)&t315, (void *)(((uint8_t *)t309 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t315 + 8, (uintptr_t)(t314));
                                                                                gm_b16_8 t316 = gm_f_last_line_hk6q5l4(t315);
                                                                                uint8_t t317 = gm_f_all_white_1b9moim(t316);
                                                                                gm_l39 = t317;
                                                                            }
                                                                            uint8_t t318 = gm_l39;
                                                                            gm_l30 = t318;
                                                                            {
                                                                                {
                                                                                    gm_t9qkh0rsooc8d t319 = gm_l26;
                                                                                    uint8_t t320 = GM_LD(uint8_t, (((uint8_t *)&t319) + 0));
                                                                                    uint8_t t321 = (uint8_t)((t320 == ((uint8_t)59ULL)));
                                                                                    if (!t321) {
                                                                                        goto gm_lb59;
                                                                                    }
                                                                                    uint8_t t322 = gm_l30;
                                                                                    if (!t322) {
                                                                                        goto gm_lb59;
                                                                                    }
                                                                                    void * t323 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                                    uint64_t t324 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                                    uint64_t t325 = gm_l13;
                                                                                    uint64_t t326 = (uintptr_t)t325;
                                                                                    uint64_t t327 = (uintptr_t)t324;
                                                                                    if (t326 > t327 || t327 > (uintptr_t)t324) gm_trap_slice(t326, t327, t324, gm_src8kcterbt0p7b, 196, 80);
                                                                                    uint64_t t328 = ((uintptr_t)t324) - (uintptr_t)t325;
                                                                                    gm_b16_8 t329;
                                                                                    GM_ST(void *, (uint8_t *)&t329, (void *)(((uint8_t *)t323 + (uintptr_t)t325 * 1)));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t329 + 8, (uintptr_t)(t328));
                                                                                    gm_t9qkh0rsooc8d t330;
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t330 + 0), ((uint8_t)59ULL));
                                                                                    uint8_t t331 = gm_f_starts_with_non_white_o0cd8c4(t329);
                                                                                    uint8_t t332 = (uint8_t)!t331;
                                                                                    if (!t332) {
                                                                                        goto gm_lb59;
                                                                                    }
                                                                                    gm_l15 = ((uint8_t)0);
                                                                                    goto gm_lb58;
                                                                                }
gm_lb59:;
                                                                            }
gm_lb58:;
                                                                            {
                                                                                {
                                                                                    gm_t9qkh0rsooc8d t333 = gm_l26;
                                                                                    uint8_t t334 = GM_LD(uint8_t, (((uint8_t *)&t333) + 0));
                                                                                    uint8_t t335 = (uint8_t)((t334 == ((uint8_t)59ULL)));
                                                                                    if (!t335) {
                                                                                        goto gm_lb61;
                                                                                    }
                                                                                    gm_t9qkh0rsooc8d t336;
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t336 + 0), ((uint8_t)59ULL));
                                                                                    {
                                                                                        {
                                                                                            uint8_t t337 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                                                            uint8_t t338 = (uint8_t)(t337 == ((uint8_t)3ULL));
                                                                                            if (!t338) {
                                                                                                goto gm_lb63;
                                                                                            }
                                                                                            gm_l41 = ((uint8_t)1);
                                                                                            goto gm_lb62;
                                                                                        }
gm_lb63:;
                                                                                        {
                                                                                            gm_l41 = ((uint8_t)0);
                                                                                            goto gm_lb62;
                                                                                        }
gm_lb64:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 200, 38);
                                                                                    }
gm_lb62:;
                                                                                    uint8_t t339 = gm_l41;
                                                                                    if (!t339) {
                                                                                        goto gm_lb61;
                                                                                    }
                                                                                    uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                    uint8_t t341 = (t340 > ((uint64_t)0ULL));
                                                                                    if (t341) {
                                                                                        void * t342 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                        uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                        uint64_t t344 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                        uint64_t x347 = t344;
                                                                                        uint64_t r345 = (uint64_t)(x347 - ((uint64_t)1ULL)); bool o346 = r345 > x347;
                                                                                        if (o346) gm_trap("integer overflow in `-`", gm_src8kcterbt0p7b, 201, 54);
                                                                                        uint64_t t348 = r345;
                                                                                        if ((uintptr_t)t348 >= (uintptr_t)(t343)) gm_trap_index((uintptr_t)t348, t343, gm_src8kcterbt0p7b, 201, 48);
                                                                                        uint64_t t349 = GM_LD(uint64_t, ((((uint8_t *)t342) + (uintptr_t)t348 * 40) + 8));
                                                                                        uint64_t t350 = gm_l12;
                                                                                        uint8_t t351 = ((t349 == t350));
                                                                                        gm_l42 = t351;
                                                                                    } else {
                                                                                        gm_l42 = ((uint8_t)0);
                                                                                    }
                                                                                    uint8_t t352 = gm_l42;
                                                                                    gm_l14 = t352;
                                                                                    void * t353 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                                                    uint64_t t354 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                                                    uint64_t t355 = gm_l10;
                                                                                    uint64_t r356; bool o357 = __builtin_add_overflow(t355, ((uint64_t)1ULL), &r356);
                                                                                    if (o357) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 202, 41);
                                                                                    uint64_t t358 = r356;
                                                                                    if ((uintptr_t)t358 >= (uintptr_t)(t354)) gm_trap_index((uintptr_t)t358, t354, gm_src8kcterbt0p7b, 202, 36);
                                                                                    uint32_t t359 = GM_LD(uint32_t, (((((uint8_t *)t353) + (uintptr_t)t358 * 48) + 32) + 4));
                                                                                    uint64_t t360 = (uint64_t)t359;
                                                                                    uint64_t t361 = gm_l13;
                                                                                    uint8_t t362 = ((t360 == t361));
                                                                                    gm_l15 = t362;
                                                                                    goto gm_lb60;
                                                                                }
gm_lb61:;
                                                                            }
gm_lb60:;
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb50:;
                                                                    }
                                                                    {
                                                                        {
                                                                            uint8_t t363 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t364 = (uint8_t)(t363 == ((uint8_t)56ULL));
                                                                            if (!t364) {
                                                                                goto gm_lb65;
                                                                            }
                                                                            gm_tf5srh4mp4b3i t365 = gm_l7;
                                                                            uint64_t t366 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                                            gm_tf5srh4mp4b3i t367;
                                                                            GM_ST(uint8_t, (uint8_t *)&t367 + 9, 0);
                                                                            GM_ST(uint16_t, (uint8_t *)&t367 + 10, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&t367 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t367), t366);
                                                                            ((uint8_t *)&t367)[8] = 1;
                                                                            uint8_t t368 = (!gm_eq7mri15hk78(((uint8_t *)&t365), ((uint8_t *)&t367)));
                                                                            gm_l14 = t368;
                                                                            uint8_t t369 = gm_l14;
                                                                            if (t369) {
                                                                                uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                                                gm_tf5srh4mp4b3i t371;
                                                                                GM_ST(uint8_t, (uint8_t *)&t371 + 9, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&t371 + 10, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&t371 + 12, 0);
                                                                                GM_ST(uint64_t, ((uint8_t *)&t371), t370);
                                                                                ((uint8_t *)&t371)[8] = 1;
                                                                                gm_l43 = t371;
                                                                            } else {
                                                                                gm_tf5srh4mp4b3i t372;
                                                                                memset(&t372, 0, sizeof t372);
                                                                                gm_l43 = t372;
                                                                            }
                                                                            gm_tf5srh4mp4b3i t373 = gm_l43;
                                                                            gm_l7 = t373;
                                                                            gm_b16_8 t374 = gm_l1;
                                                                            uint64_t t375 = gm_l10;
                                                                            uint8_t t376 = gm_f_is_label_colon_rkt3ka8(t374, t375);
                                                                            uint8_t t377 = (uint8_t)!t376;
                                                                            if (t377) {
                                                                                gm_l15 = ((uint8_t)0);
                                                                            }
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb65:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t378 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t379 = (uint8_t)(t378 == ((uint8_t)45ULL));
                                                                                    if (!t379) {
                                                                                        goto gm_lb68;
                                                                                    }
                                                                                    goto gm_lb67;
                                                                                }
gm_lb68:;
                                                                                {
                                                                                    uint8_t t380 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t381 = (uint8_t)(t380 == ((uint8_t)47ULL));
                                                                                    if (!t381) {
                                                                                        goto gm_lb69;
                                                                                    }
                                                                                    goto gm_lb67;
                                                                                }
gm_lb69:;
                                                                                goto gm_lb66;
                                                                            }
gm_lb67:;
                                                                            uint8_t t382 = gm_l22;
                                                                            gm_l14 = t382;
                                                                            uint8_t t383 = gm_l22;
                                                                            uint8_t t384 = (uint8_t)!t383;
                                                                            gm_l15 = t384;
                                                                            uint8_t t385 = gm_l22;
                                                                            gm_l3 = t385;
                                                                            goto gm_lb24;
                                                                        }
gm_lb66:;
                                                                        {
                                                                            uint8_t t386 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t387 = (uint8_t)(t386 == ((uint8_t)46ULL));
                                                                            if (!t387) {
                                                                                goto gm_lb70;
                                                                            }
                                                                            uint8_t t388 = gm_l22;
                                                                            uint8_t t389 = (uint8_t)!t388;
                                                                            if (t389) {
                                                                                gm_l15 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_b16_8 t390 = gm_l1;
                                                                                uint64_t t391 = gm_l10;
                                                                                uint64_t r392; bool o393 = __builtin_add_overflow(t391, ((uint64_t)1ULL), &r392);
                                                                                if (o393) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 223, 50);
                                                                                uint64_t t394 = r392;
                                                                                uint8_t t395 = gm_f_type_follows_2br4pnf(t390, t394);
                                                                                if (t395) {
                                                                                    gm_l14 = ((uint8_t)1);
                                                                                    gm_l15 = ((uint8_t)1);
                                                                                    gm_l3 = ((uint8_t)0);
                                                                                } else {
                                                                                    gm_l14 = ((uint8_t)1);
                                                                                }
                                                                            }
                                                                            goto gm_lb24;
                                                                        }
gm_lb70:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t396 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t397 = (uint8_t)(t396 == ((uint8_t)1ULL));
                                                                                    if (!t397) {
                                                                                        goto gm_lb73;
                                                                                    }
                                                                                    goto gm_lb72;
                                                                                }
gm_lb73:;
                                                                                {
                                                                                    uint8_t t398 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t399 = (uint8_t)(t398 == ((uint8_t)7ULL));
                                                                                    if (!t399) {
                                                                                        goto gm_lb74;
                                                                                    }
                                                                                    goto gm_lb72;
                                                                                }
gm_lb74:;
                                                                                {
                                                                                    uint8_t t400 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t401 = (uint8_t)(t400 == ((uint8_t)9ULL));
                                                                                    if (!t401) {
                                                                                        goto gm_lb75;
                                                                                    }
                                                                                    goto gm_lb72;
                                                                                }
gm_lb75:;
                                                                                goto gm_lb71;
                                                                            }
gm_lb72:;
                                                                            uint8_t t402 = gm_l22;
                                                                            uint8_t t403 = (uint8_t)!t402;
                                                                            gm_l15 = t403;
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb71:;
                                                                    }
                                                                    {
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t404 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t405 = (uint8_t)(t404 == ((uint8_t)48ULL));
                                                                                    if (!t405) {
                                                                                        goto gm_lb78;
                                                                                    }
                                                                                    goto gm_lb77;
                                                                                }
gm_lb78:;
                                                                                {
                                                                                    uint8_t t406 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t407 = (uint8_t)(t406 == ((uint8_t)49ULL));
                                                                                    if (!t407) {
                                                                                        goto gm_lb79;
                                                                                    }
                                                                                    goto gm_lb77;
                                                                                }
gm_lb79:;
                                                                                goto gm_lb76;
                                                                            }
gm_lb77:;
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb76:;
                                                                        {
                                                                            uint8_t t408 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t409 = (uint8_t)(t408 == ((uint8_t)53ULL));
                                                                            if (!t409) {
                                                                                goto gm_lb80;
                                                                            }
                                                                            gm_l3 = ((uint8_t)1);
                                                                            goto gm_lb24;
                                                                        }
gm_lb80:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t410 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t411 = (uint8_t)(t410 == ((uint8_t)68ULL));
                                                                                    if (!t411) {
                                                                                        goto gm_lb83;
                                                                                    }
                                                                                    goto gm_lb82;
                                                                                }
gm_lb83:;
                                                                                {
                                                                                    uint8_t t412 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t413 = (uint8_t)(t412 == ((uint8_t)69ULL));
                                                                                    if (!t413) {
                                                                                        goto gm_lb84;
                                                                                    }
                                                                                    goto gm_lb82;
                                                                                }
gm_lb84:;
                                                                                goto gm_lb81;
                                                                            }
gm_lb82:;
                                                                            void * t414 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                            uint64_t t415 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                            uint64_t t416 = gm_l12;
                                                                            uint64_t t417 = gm_l13;
                                                                            uint64_t t418 = (uintptr_t)t416;
                                                                            uint64_t t419 = (uintptr_t)t417;
                                                                            if (t418 > t419 || t419 > (uintptr_t)t415) gm_trap_slice(t418, t419, t415, gm_src8kcterbt0p7b, 239, 29);
                                                                            uint64_t t420 = ((uintptr_t)t417) - (uintptr_t)t416;
                                                                            gm_b16_8 t421;
                                                                            GM_ST(void *, (uint8_t *)&t421, (void *)(((uint8_t *)t414 + (uintptr_t)t416 * 1)));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t421 + 8, (uintptr_t)(t420));
                                                                            gm_l31 = t421;
                                                                            {
                                                                                {
                                                                                    gm_b16_8 t422 = gm_l31;
                                                                                    gm_b16_8 t423;
                                                                                    GM_ST(void *, (uint8_t *)&t423, (void *)(gm_sm7emfdvcb7c2));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t423 + 8, (uintptr_t)(2));
                                                                                    uint8_t t424 = gm_f_contains_gkki4kq(t422, t423);
                                                                                    uint8_t t425 = (uint8_t)!t424;
                                                                                    if (!t425) {
                                                                                        goto gm_lb86;
                                                                                    }
                                                                                    gm_b16_8 t426 = gm_l31;
                                                                                    gm_tf5srh4mp4b3i t427 = gm_f_index_of_hdeg351(t426, ((uint8_t)10ULL));
                                                                                    gm_l45 = t427;
                                                                                    {
                                                                                        {
                                                                                            uint8_t t428 = (uint8_t)((((uint8_t *)&gm_l45))[8] != 0);
                                                                                            if (t428) {
                                                                                                goto gm_lb88;
                                                                                            }
                                                                                            gm_l44 = ((uint8_t)1);
                                                                                            goto gm_lb87;
                                                                                        }
gm_lb88:;
                                                                                        {
                                                                                            gm_l44 = ((uint8_t)0);
                                                                                            goto gm_lb87;
                                                                                        }
gm_lb89:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 240, 57);
                                                                                    }
gm_lb87:;
                                                                                    uint8_t t429 = gm_l44;
                                                                                    if (!t429) {
                                                                                        goto gm_lb86;
                                                                                    }
                                                                                    gm_t9qkh0rsooc8d t430 = gm_l26;
                                                                                    gm_b16_8 t431 = gm_f_punct_text_ov4r40u(t430);
                                                                                    gm_l19 = t431;
                                                                                    goto gm_lb85;
                                                                                }
gm_lb86:;
                                                                            }
gm_lb85:;
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb81:;
                                                                    }
                                                                    {
                                                                        {
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb90:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 143, 26);
                                                                    }
                                                                }
gm_lb24:;
                                                            }
                                                            {
                                                                goto gm_lb11;
                                                            }
                                                        }
gm_lb23:;
                                                    }
                                                    {
                                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 134, 9);
                                                    }
                                                }
gm_lb11:;
                                            }
                                            {
                                                uint64_t t432 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                                uint8_t t433 = ((t432 == ((uint64_t)0ULL)));
                                                if (t433) {
                                                    void * t434 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                    uint64_t t435 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                    uint64_t t436 = gm_l12;
                                                    uint64_t t437 = gm_l13;
                                                    uint64_t t438 = (uintptr_t)t436;
                                                    uint64_t t439 = (uintptr_t)t437;
                                                    if (t438 > t439 || t439 > (uintptr_t)t435) gm_trap_slice(t438, t439, t435, gm_src8kcterbt0p7b, 246, 33);
                                                    uint64_t t440 = ((uintptr_t)t437) - (uintptr_t)t436;
                                                    gm_b16_8 t441;
                                                    GM_ST(void *, (uint8_t *)&t441, (void *)(((uint8_t *)t434 + (uintptr_t)t436 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t441 + 8, (uintptr_t)(t440));
                                                    gm_l19 = t441;
                                                }
                                                void * t442 = (void *)((uint8_t *)&F.l2);
                                                uint64_t t443 = gm_l12;
                                                uint64_t t444 = gm_l13;
                                                gm_b16_8 t445 = gm_l19;
                                                uint8_t t446 = gm_l14;
                                                uint8_t t447 = gm_l15;
                                                uint8_t t448 = gm_l16;
                                                uint8_t t449 = gm_l17;
                                                uint8_t t450 = gm_l18;
                                                gm_t88jm1dgsmkjs t451;
                                                GM_ST(uint8_t, (uint8_t *)&t451 + 37, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t451 + 38, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t451 + 0), t443);
                                                GM_ST(uint64_t, ((uint8_t *)&t451 + 8), t444);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t451 + 16), t445);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 32), t446);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 33), t447);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 34), t448);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 35), t449);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 36), t450);
                                                gm_b0_1 t452 = gm_f_push_n6hbl90_s8bq5vr((void *)NULL, cx, NULL, t442, &t451);
                                                if (gm_unw.kind) {
                                                    goto gm_ld92_2;
                                                }
                                                uint64_t t453 = gm_l10;
                                                gm_tf5srh4mp4b3i t454;
                                                GM_ST(uint8_t, (uint8_t *)&t454 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t454 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t454 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t454), t453);
                                                ((uint8_t *)&t454)[8] = 1;
                                                gm_l4 = t454;
                                                goto gm_lb5;
                                            }
                                        }
gm_lb6:;
                                    }
                                    {
                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 113, 5);
                                    }
                                }
gm_lb5:;
                            }
gm_lb4:;
                        }
                        {
                            uint64_t t455 = gm_l9;
                            uint64_t t456 = (uint64_t)((uint64_t)t455 + (uint64_t)((uint64_t)1ULL));
                            gm_l9 = t456;
                        }
                    }
                }
gm_lb2:;
            }
            {
                memmove(((uint8_t *)&gm_l32), ((uint8_t *)&F.l2), 40);
            }
        }
        {
            void * t458 = (void *)((uint8_t *)&F.l6);
            gm_f_deinit_d5p9g61(t458);
        }
        {
            void * t460 = (void *)((uint8_t *)&F.l5);
            gm_f_deinit_00kfno3(t460);
        }
        goto gm_ls461;
gm_ld92_2:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t463 = (void *)((uint8_t *)&F.l6);
            gm_f_deinit_d5p9g61(t463);
            gm_unw = gm_saved;
        }
gm_ld92_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t465 = (void *)((uint8_t *)&F.l5);
            gm_f_deinit_00kfno3(t465);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls461:;
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l32), 40);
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
__attribute__((aligned(4))) void gm_f_classify_e96658j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_classify_e96658j F;
    gm_b16_8 gm_l0; /* src */
    gm_b16_8 gm_l1; /* toks */
    uint8_t gm_l3; /* ends */
    gm_tf5srh4mp4b3i gm_l4; /* prev */
    gm_tf5srh4mp4b3i gm_l7; /* colon_at */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    uint64_t gm_l12; /* lo */
    uint64_t gm_l13; /* hi */
    uint8_t gm_l14; /* tb */
    uint8_t gm_l15; /* ta */
    uint8_t gm_l16; /* open */
    uint8_t gm_l17; /* close */
    uint8_t gm_l18; /* match_body */
    gm_b16_8 gm_l19; /* txt */
    uint64_t gm_l20; /* p */
    gm_t3fcbuehh3bs2 gm_l21; /* prev_kind */
    uint8_t gm_l22; /* operand_before */
    uint64_t gm_l23; /* c */
    gm_b16_8 gm_l24; /* s */
    gm_t9qkh0rsooc8d gm_l25; /* k */
    gm_t9qkh0rsooc8d gm_l26; /* p */
    uint8_t gm_l27; /* attr */
    gm_tk0j6u2miomub gm_l28; /* popped */
    gm_t553jgmqd1tlr gm_l29; /* o */
    uint8_t gm_l30; /* starts_line */
    gm_b16_8 gm_l31; /* word */
    GM_STACK_CHECK(&F, 2839u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij gm_l32;
    uint8_t gm_l33;
    uint8_t gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    uint8_t gm_l41;
    uint8_t gm_l42;
    gm_tf5srh4mp4b3i gm_l43;
    uint8_t gm_l44;
    gm_tf5srh4mp4b3i gm_l45;
    {
        {
            {
                gm_trqfvmjtt4sij t93;
                gm_f_list_hcibotv_sso7d0d((void *)&t93, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t93;
                gm_l3 = ((uint8_t)0);
                gm_tf5srh4mp4b3i t94;
                memset(&t94, 0, sizeof t94);
                gm_l4 = t94;
                gm_trqfvmjtt4sij t95;
                gm_f_list_hngjb9i_sso7d0d((void *)&t95, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t95;
                gm_trqfvmjtt4sij t96;
                gm_f_list_5dhgg4i_sso7d0d((void *)&t96, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld92_1;
                }
                F.l6 = t96;
                gm_tf5srh4mp4b3i t97;
                memset(&t97, 0, sizeof t97);
                gm_l7 = t97;
                gm_l9 = ((uint64_t)0ULL);
                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                gm_l8 = t98;
                {
                    for (;;) {
                        {
                            uint64_t t99 = gm_l9;
                            uint64_t t100 = gm_l8;
                            uint8_t t101 = (t99 < t100);
                            if (!t101) {
                                goto gm_lb2;
                            }
                            {
                                {
                                    {
                                        {
                                            {
                                                uint64_t t102 = gm_l9;
                                                gm_l10 = t102;
                                                void * t103 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                uint64_t t105 = gm_l10;
                                                memmove(((uint8_t *)&F.l11), (((uint8_t *)t103) + (uintptr_t)t105 * 48), 48);
                                                uint32_t t106 = GM_LD(uint32_t, ((((uint8_t *)&F.l11) + 32) + 4));
                                                uint64_t t107 = (uint64_t)t106;
                                                gm_l12 = t107;
                                                uint32_t t108 = GM_LD(uint32_t, ((((uint8_t *)&F.l11) + 32) + 8));
                                                uint64_t t109 = (uint64_t)t108;
                                                gm_l13 = t109;
                                                gm_l14 = ((uint8_t)0);
                                                gm_l15 = ((uint8_t)0);
                                                gm_l16 = ((uint8_t)0);
                                                gm_l17 = ((uint8_t)0);
                                                gm_l18 = ((uint8_t)0);
                                                gm_b16_8 t110;
                                                GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sr4qbrk6tlgaa));
                                                GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(0));
                                                gm_l19 = t110;
                                                {
                                                    {
                                                        uint8_t t111 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                                                        if (!t111) {
                                                            goto gm_lb8;
                                                        }
                                                        uint64_t t112 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                                                        gm_l20 = t112;
                                                        void * t113 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                        uint64_t t115 = gm_l20;
                                                        if ((uintptr_t)t115 >= (uintptr_t)(t114)) gm_trap_index((uintptr_t)t115, t114, gm_src8kcterbt0p7b, 123, 38);
                                                        memmove(((uint8_t *)&gm_l21), (((uint8_t *)t113) + (uintptr_t)t115 * 48), 32);
                                                        goto gm_lb7;
                                                    }
gm_lb8:;
                                                    GM_ST(uint8_t, (uint8_t *)&gm_l21 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&gm_l21 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&gm_l21 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l21 + 8, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l21 + 16, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l21 + 24, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&gm_l21 + 0), ((uint8_t)9ULL));
                                                }
gm_lb7:;
                                                uint8_t t116 = gm_l3;
                                                if (t116) {
                                                    gm_t9qkh0rsooc8d t117;
                                                    GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)67ULL));
                                                    uint8_t t118 = gm_f_is_punct_hnuckjb(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l21)), t117);
                                                    uint8_t t119 = (uint8_t)!t118;
                                                    gm_l33 = t119;
                                                } else {
                                                    gm_l33 = ((uint8_t)0);
                                                }
                                                uint8_t t120 = gm_l33;
                                                gm_l22 = t120;
                                                gm_t9qkh0rsooc8d t121;
                                                GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)58ULL));
                                                gm_t9qkh0rsooc8d t122;
                                                GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)57ULL));
                                                gm_t9qkh0rsooc8d t123;
                                                GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)66ULL));
                                                gm_t9qkh0rsooc8d t124;
                                                GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)67ULL));
                                                gm_t9qkh0rsooc8d t125;
                                                GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)60ULL));
                                                gm_t9qkh0rsooc8d t126;
                                                GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)22ULL));
                                                gm_t9qkh0rsooc8d t127;
                                                GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)54ULL));
                                                gm_t9qkh0rsooc8d t128;
                                                GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)55ULL));
                                                gm_t3fcbuehh3bs2 t129;
                                                GM_ST(uint8_t, (uint8_t *)&t129 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t129 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t129 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t129 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t129 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t129 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t129 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t129 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t129 + 8), t121);
                                                gm_t3fcbuehh3bs2 t130;
                                                GM_ST(uint8_t, (uint8_t *)&t130 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t130 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t130 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t130 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t130 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t130 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t130 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t130 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t130 + 8), t122);
                                                gm_t3fcbuehh3bs2 t131;
                                                GM_ST(uint8_t, (uint8_t *)&t131 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t131 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t131 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t131 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t131 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t131 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t131 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t131 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t131 + 8), t123);
                                                gm_t3fcbuehh3bs2 t132;
                                                GM_ST(uint8_t, (uint8_t *)&t132 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t132 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t132 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t132 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t132 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t132 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t132 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t132 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t132 + 8), t124);
                                                gm_t3fcbuehh3bs2 t133;
                                                GM_ST(uint8_t, (uint8_t *)&t133 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t133 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t133 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t133 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t133 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t133 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t133 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t133 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t133 + 8), t125);
                                                gm_t3fcbuehh3bs2 t134;
                                                GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t134 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t134 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t134 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t134 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t134 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t134 + 8), t126);
                                                gm_t3fcbuehh3bs2 t135;
                                                GM_ST(uint8_t, (uint8_t *)&t135 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t135 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t135 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t135 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t135 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t135 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t135 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t135 + 8), t127);
                                                gm_t3fcbuehh3bs2 t136;
                                                GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t136 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t136 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t136 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t136 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t136 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t136 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t136 + 8), t128);
                                                gm_tstqsiik3hhv3 t137;
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 0), t129);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 32), t130);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 64), t131);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 96), t132);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 128), t133);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 160), t134);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 192), t135);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t137 + 224), t136);
                                                gm_t3fcbuehh3bs2 t138 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l11));
                                                uint8_t t139 = 0;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 0, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 32, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 64, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 96, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 128, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 160, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 192, ((uint8_t *)&t138))) t139 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t137) + 224, ((uint8_t *)&t138))) t139 = 1;
                                                uint8_t t140 = (uint8_t)(t139);
                                                if (t140) {
                                                    gm_tf5srh4mp4b3i t141;
                                                    memset(&t141, 0, sizeof t141);
                                                    gm_l7 = t141;
                                                }
                                            }
                                            {
                                                gm_t9qkh0rsooc8d t142;
                                                GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)63ULL));
                                                gm_t9qkh0rsooc8d t143;
                                                GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)65ULL));
                                                gm_t3fcbuehh3bs2 t144;
                                                GM_ST(uint8_t, (uint8_t *)&t144 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t144 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t144 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t144 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t144 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t144 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t144 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t144 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t144 + 8), t142);
                                                gm_t3fcbuehh3bs2 t145;
                                                GM_ST(uint8_t, (uint8_t *)&t145 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t145 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t145 + 4, 0);
                                                GM_ST(uint8_t, (uint8_t *)&t145 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t145 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t145 + 12, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t145 + 16, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t145 + 24, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)8ULL));
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t145 + 8), t143);
                                                gm_t23tohc57ebhi t146;
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t146 + 0), t144);
                                                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t146 + 32), t145);
                                                gm_t3fcbuehh3bs2 t147 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l11));
                                                uint8_t t148 = 0;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t146) + 0, ((uint8_t *)&t147))) t148 = 1;
                                                if (gm_eqt7ftn1841u(((uint8_t *)&t146) + 32, ((uint8_t *)&t147))) t148 = 1;
                                                uint8_t t149 = (uint8_t)(t148);
                                                if (t149) {
                                                    {
                                                        {
                                                            uint8_t t150 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
                                                            if (!t150) {
                                                                goto gm_lb10;
                                                            }
                                                            uint64_t t151 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                                                            gm_l23 = t151;
                                                            uint64_t t152 = gm_l23;
                                                            uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                            uint8_t t154 = (t152 >= t153);
                                                            if (!t154) {
                                                                goto gm_lb10;
                                                            }
                                                            gm_tf5srh4mp4b3i t155;
                                                            memset(&t155, 0, sizeof t155);
                                                            gm_l7 = t155;
                                                            goto gm_lb9;
                                                        }
gm_lb10:;
                                                    }
gm_lb9:;
                                                }
                                                {
                                                    {
                                                        {
                                                            uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                            uint8_t t157 = (uint8_t)(t156 == ((uint8_t)9ULL));
                                                            if (!t157) {
                                                                goto gm_lb12;
                                                            }
                                                            goto gm_lb2;
                                                        }
gm_lb12:;
                                                        {
                                                            uint8_t t158 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                            uint8_t t159 = (uint8_t)(t158 == ((uint8_t)0ULL));
                                                            if (!t159) {
                                                                goto gm_lb13;
                                                            }
                                                            gm_b16_8 t160 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 8));
                                                            gm_l24 = t160;
                                                            gm_b16_8 t161 = gm_l24;
                                                            gm_b16_8 t162;
                                                            GM_ST(void *, (uint8_t *)&t162, (void *)(gm_stugmrojdno85));
                                                            GM_ST(uintptr_t, (uint8_t *)&t162 + 8, (uintptr_t)(5));
                                                            uint8_t t163 = (!gm_eq0iqiubfm7e(((uint8_t *)&t161), ((uint8_t *)&t162)));
                                                            gm_l3 = t163;
                                                            goto gm_lb11;
                                                        }
gm_lb13:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t165 = (uint8_t)(t164 == ((uint8_t)1ULL));
                                                                    if (!t165) {
                                                                        goto gm_lb16;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb16:;
                                                                {
                                                                    uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t167 = (uint8_t)(t166 == ((uint8_t)3ULL));
                                                                    if (!t167) {
                                                                        goto gm_lb17;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb17:;
                                                                {
                                                                    uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t169 = (uint8_t)(t168 == ((uint8_t)4ULL));
                                                                    if (!t169) {
                                                                        goto gm_lb18;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb18:;
                                                                {
                                                                    uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t171 = (uint8_t)(t170 == ((uint8_t)5ULL));
                                                                    if (!t171) {
                                                                        goto gm_lb19;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb19:;
                                                                {
                                                                    uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                    uint8_t t173 = (uint8_t)(t172 == ((uint8_t)6ULL));
                                                                    if (!t173) {
                                                                        goto gm_lb20;
                                                                    }
                                                                    goto gm_lb15;
                                                                }
gm_lb20:;
                                                                goto gm_lb14;
                                                            }
gm_lb15:;
                                                            gm_l3 = ((uint8_t)1);
                                                            goto gm_lb11;
                                                        }
gm_lb14:;
                                                        {
                                                            uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                            uint8_t t175 = (uint8_t)(t174 == ((uint8_t)7ULL));
                                                            if (!t175) {
                                                                goto gm_lb21;
                                                            }
                                                            gm_l3 = ((uint8_t)0);
                                                            goto gm_lb11;
                                                        }
gm_lb21:;
                                                        {
                                                            uint8_t t176 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                            uint8_t t177 = (uint8_t)(t176 == ((uint8_t)2ULL));
                                                            if (!t177) {
                                                                goto gm_lb22;
                                                            }
                                                            gm_t9qkh0rsooc8d t178 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l11) + 8));
                                                            gm_l25 = t178;
                                                            gm_t9qkh0rsooc8d t179 = gm_l25;
                                                            uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)&t179) + 0));
                                                            uint8_t t181 = (uint8_t)((t180 == ((uint8_t)17ULL)));
                                                            gm_t9qkh0rsooc8d t182;
                                                            GM_ST(uint8_t, ((uint8_t *)&t182 + 0), ((uint8_t)17ULL));
                                                            if (t181) {
                                                                void * t183 = (void *)((uint8_t *)&F.l6);
                                                                uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                                gm_b0_1 t185 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t183, t184);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ld92_2;
                                                                }
                                                            }
                                                            gm_t9qkh0rsooc8d t186 = gm_l25;
                                                            gm_t9qkh0rsooc8d t187;
                                                            GM_ST(uint8_t, ((uint8_t *)&t187 + 0), ((uint8_t)25ULL));
                                                            gm_t9qkh0rsooc8d t188;
                                                            GM_ST(uint8_t, ((uint8_t *)&t188 + 0), ((uint8_t)10ULL));
                                                            gm_t9qkh0rsooc8d t189;
                                                            GM_ST(uint8_t, ((uint8_t *)&t189 + 0), ((uint8_t)19ULL));
                                                            gm_tk22flr9mh3ql t190;
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t190 + 0), t187);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t190 + 1), t188);
                                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t190 + 2), t189);
                                                            uint8_t t191 = 0;
                                                            if (gm_eq2ceic3f8rp(((uint8_t *)&t190) + 0, ((uint8_t *)&t186))) t191 = 1;
                                                            if (gm_eq2ceic3f8rp(((uint8_t *)&t190) + 1, ((uint8_t *)&t186))) t191 = 1;
                                                            if (gm_eq2ceic3f8rp(((uint8_t *)&t190) + 2, ((uint8_t *)&t186))) t191 = 1;
                                                            uint8_t t192 = (uint8_t)(t191);
                                                            gm_l3 = t192;
                                                            goto gm_lb11;
                                                        }
gm_lb22:;
                                                    }
                                                    {
                                                        {
                                                            {
                                                                uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                                                                uint8_t t194 = (uint8_t)(t193 == ((uint8_t)8ULL));
                                                                if (!t194) {
                                                                    goto gm_lb23;
                                                                }
                                                                gm_t9qkh0rsooc8d t195 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l11) + 8));
                                                                gm_l26 = t195;
                                                                {
                                                                    {
                                                                        {
                                                                            uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t197 = (uint8_t)(t196 == ((uint8_t)62ULL));
                                                                            if (!t197) {
                                                                                goto gm_lb25;
                                                                            }
                                                                            uint8_t t198 = gm_l3;
                                                                            if (t198) {
                                                                                gm_l36 = ((uint8_t)1);
                                                                            } else {
                                                                                uint8_t t199 = gm_f_tight_paren_prev_p7h76um(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l21)));
                                                                                gm_l36 = t199;
                                                                            }
                                                                            uint8_t t200 = gm_l36;
                                                                            if (t200) {
                                                                                gm_l35 = ((uint8_t)1);
                                                                            } else {
                                                                                {
                                                                                    {
                                                                                        uint8_t t201 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                                                        uint8_t t202 = (uint8_t)(t201 == ((uint8_t)7ULL));
                                                                                        if (!t202) {
                                                                                            goto gm_lb27;
                                                                                        }
                                                                                        gm_l37 = ((uint8_t)1);
                                                                                        goto gm_lb26;
                                                                                    }
gm_lb27:;
                                                                                    {
                                                                                        uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                                                        uint8_t t204 = (uint8_t)(t203 == ((uint8_t)6ULL));
                                                                                        if (!t204) {
                                                                                            goto gm_lb28;
                                                                                        }
                                                                                        gm_l37 = ((uint8_t)1);
                                                                                        goto gm_lb26;
                                                                                    }
gm_lb28:;
                                                                                    {
                                                                                        gm_l37 = ((uint8_t)0);
                                                                                        goto gm_lb26;
                                                                                    }
gm_lb29:;
                                                                                    gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 145, 65);
                                                                                }
gm_lb26:;
                                                                                uint8_t t205 = gm_l37;
                                                                                gm_l35 = t205;
                                                                            }
                                                                            uint8_t t206 = gm_l35;
                                                                            if (t206) {
                                                                                gm_l34 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_t9qkh0rsooc8d t207;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)46ULL));
                                                                                uint8_t t208 = gm_f_is_punct_hnuckjb(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l21)), t207);
                                                                                gm_l34 = t208;
                                                                            }
                                                                            uint8_t t209 = gm_l34;
                                                                            gm_l14 = t209;
                                                                            gm_l15 = ((uint8_t)1);
                                                                            gm_l16 = ((uint8_t)1);
                                                                            {
                                                                                {
                                                                                    uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                                                    uint8_t t211 = (uint8_t)(t210 == ((uint8_t)7ULL));
                                                                                    if (!t211) {
                                                                                        goto gm_lb31;
                                                                                    }
                                                                                    gm_l27 = ((uint8_t)1);
                                                                                    goto gm_lb30;
                                                                                }
gm_lb31:;
                                                                                {
                                                                                    gm_l27 = ((uint8_t)0);
                                                                                    goto gm_lb30;
                                                                                }
gm_lb32:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 148, 29);
                                                                            }
gm_lb30:;
                                                                            void * t212 = (void *)((uint8_t *)&F.l5);
                                                                            uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                            uint8_t t214 = gm_l27;
                                                                            gm_t553jgmqd1tlr t215;
                                                                            GM_ST(uint16_t, (uint8_t *)&t215 + 10, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&t215 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t215 + 0), t213);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t215 + 8), ((uint8_t)0));
                                                                            GM_ST(uint8_t, ((uint8_t *)&t215 + 9), t214);
                                                                            gm_b0_1 t216 = gm_f_push_0uvdq16_sso7d0d((void *)NULL, cx, NULL, t212, t215);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ld92_2;
                                                                            }
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb25:;
                                                                        {
                                                                            uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t218 = (uint8_t)(t217 == ((uint8_t)64ULL));
                                                                            if (!t218) {
                                                                                goto gm_lb33;
                                                                            }
                                                                            uint8_t t219 = gm_l3;
                                                                            gm_l14 = t219;
                                                                            gm_l15 = ((uint8_t)1);
                                                                            gm_l16 = ((uint8_t)1);
                                                                            void * t220 = (void *)((uint8_t *)&F.l5);
                                                                            uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                            uint8_t t222 = gm_l3;
                                                                            uint8_t t223 = (uint8_t)!t222;
                                                                            gm_t553jgmqd1tlr t224;
                                                                            GM_ST(uint16_t, (uint8_t *)&t224 + 10, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&t224 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t224 + 0), t221);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t224 + 8), t223);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t224 + 9), ((uint8_t)0));
                                                                            gm_b0_1 t225 = gm_f_push_0uvdq16_sso7d0d((void *)NULL, cx, NULL, t220, t224);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ld92_2;
                                                                            }
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb33:;
                                                                    }
                                                                    {
                                                                        {
                                                                            uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t227 = (uint8_t)(t226 == ((uint8_t)66ULL));
                                                                            if (!t227) {
                                                                                goto gm_lb34;
                                                                            }
                                                                            {
                                                                                {
                                                                                    uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                                                    uint8_t t229 = (t228 > ((uint64_t)0ULL));
                                                                                    if (!t229) {
                                                                                        goto gm_lb36;
                                                                                    }
                                                                                    void * t230 = GM_LD(void *, ((uint8_t *)&F.l6));
                                                                                    uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                                                    uint64_t t232 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                                                    uint64_t x235 = t232;
                                                                                    uint64_t r233 = (uint64_t)(x235 - ((uint64_t)1ULL)); bool o234 = r233 > x235;
                                                                                    if (o234) gm_trap("integer overflow in `-`", gm_src8kcterbt0p7b, 160, 68);
                                                                                    uint64_t t236 = r233;
                                                                                    if ((uintptr_t)t236 >= (uintptr_t)(t231)) gm_trap_index((uintptr_t)t236, t231, gm_src8kcterbt0p7b, 160, 52);
                                                                                    uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)t230) + (uintptr_t)t236 * 8));
                                                                                    uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                                                    uint8_t t239 = ((t237 == t238));
                                                                                    if (!t239) {
                                                                                        goto gm_lb36;
                                                                                    }
                                                                                    void * t240 = (void *)((uint8_t *)&F.l6);
                                                                                    gm_tf5srh4mp4b3i t241 = gm_f_pop_j4rpvm5(t240);
                                                                                    gm_l18 = ((uint8_t)1);
                                                                                    goto gm_lb35;
                                                                                }
gm_lb36:;
                                                                            }
gm_lb35:;
                                                                            gm_b16_8 t242 = gm_l0;
                                                                            gm_b16_8 t243 = gm_l1;
                                                                            uint64_t t244 = gm_l10;
                                                                            uint8_t t245 = gm_f_adjacent_close_065uhgl(t242, t243, t244);
                                                                            gm_l15 = t245;
                                                                            gm_l16 = ((uint8_t)1);
                                                                            void * t246 = (void *)((uint8_t *)&F.l5);
                                                                            uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                            gm_t553jgmqd1tlr t248;
                                                                            GM_ST(uint16_t, (uint8_t *)&t248 + 10, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&t248 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t248 + 0), t247);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t248 + 8), ((uint8_t)0));
                                                                            GM_ST(uint8_t, ((uint8_t *)&t248 + 9), ((uint8_t)0));
                                                                            gm_b0_1 t249 = gm_f_push_0uvdq16_sso7d0d((void *)NULL, cx, NULL, t246, t248);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ld92_2;
                                                                            }
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb34:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t250 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t251 = (uint8_t)(t250 == ((uint8_t)63ULL));
                                                                                    if (!t251) {
                                                                                        goto gm_lb39;
                                                                                    }
                                                                                    goto gm_lb38;
                                                                                }
gm_lb39:;
                                                                                {
                                                                                    uint8_t t252 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t253 = (uint8_t)(t252 == ((uint8_t)65ULL));
                                                                                    if (!t253) {
                                                                                        goto gm_lb40;
                                                                                    }
                                                                                    goto gm_lb38;
                                                                                }
gm_lb40:;
                                                                                {
                                                                                    uint8_t t254 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t255 = (uint8_t)(t254 == ((uint8_t)67ULL));
                                                                                    if (!t255) {
                                                                                        goto gm_lb41;
                                                                                    }
                                                                                    goto gm_lb38;
                                                                                }
gm_lb41:;
                                                                                goto gm_lb37;
                                                                            }
gm_lb38:;
                                                                            gm_l17 = ((uint8_t)1);
                                                                            gm_l14 = ((uint8_t)1);
                                                                            void * t256 = (void *)((uint8_t *)&F.l5);
                                                                            gm_f_pop_u3dhp9e((void *)&gm_l28, t256);
                                                                            gm_l3 = ((uint8_t)1);
                                                                            {
                                                                                {
                                                                                    uint8_t t257 = (uint8_t)((((uint8_t *)&gm_l28))[16] != 0);
                                                                                    if (!t257) {
                                                                                        goto gm_lb43;
                                                                                    }
                                                                                    gm_t553jgmqd1tlr t258 = GM_LD(gm_t553jgmqd1tlr, ((uint8_t *)&gm_l28));
                                                                                    gm_l29 = t258;
                                                                                    uint8_t t259 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 9));
                                                                                    uint8_t t260 = (uint8_t)!t259;
                                                                                    gm_l3 = t260;
                                                                                    {
                                                                                        {
                                                                                            gm_t9qkh0rsooc8d t261 = gm_l26;
                                                                                            uint8_t t262 = GM_LD(uint8_t, (((uint8_t *)&t261) + 0));
                                                                                            uint8_t t263 = (uint8_t)((t262 == ((uint8_t)65ULL)));
                                                                                            if (!t263) {
                                                                                                goto gm_lb45;
                                                                                            }
                                                                                            uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 8));
                                                                                            if (!t264) {
                                                                                                goto gm_lb45;
                                                                                            }
                                                                                            gm_b16_8 t265 = gm_l1;
                                                                                            uint64_t t266 = gm_l10;
                                                                                            uint64_t r267; bool o268 = __builtin_add_overflow(t266, ((uint64_t)1ULL), &r267);
                                                                                            if (o268) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 176, 100);
                                                                                            uint64_t t269 = r267;
                                                                                            gm_t9qkh0rsooc8d t270;
                                                                                            GM_ST(uint8_t, ((uint8_t *)&t270 + 0), ((uint8_t)65ULL));
                                                                                            gm_t3fcbuehh3bs2 t271;
                                                                                            gm_f_kind_at_lviicpm((void *)&t271, t265, t269);
                                                                                            uint8_t t272 = gm_f_starts_type_after_bracke_9p8imef(&t271);
                                                                                            if (!t272) {
                                                                                                goto gm_lb45;
                                                                                            }
                                                                                            gm_l15 = ((uint8_t)1);
                                                                                            gm_l3 = ((uint8_t)0);
                                                                                            goto gm_lb44;
                                                                                        }
gm_lb45:;
                                                                                    }
gm_lb44:;
                                                                                    gm_t9qkh0rsooc8d t273 = gm_l26;
                                                                                    uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)&t273) + 0));
                                                                                    uint8_t t275 = (uint8_t)((t274 == ((uint8_t)67ULL)));
                                                                                    gm_t9qkh0rsooc8d t276;
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t276 + 0), ((uint8_t)67ULL));
                                                                                    if (t275) {
                                                                                        uint64_t t277 = GM_LD(uint64_t, ((uint8_t *)&gm_l29));
                                                                                        uint64_t r278; bool o279 = __builtin_add_overflow(t277, ((uint64_t)1ULL), &r278);
                                                                                        if (o279) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 181, 34);
                                                                                        uint64_t t280 = r278;
                                                                                        uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                        uint8_t t282 = ((t280 == t281));
                                                                                        if (t282) {
                                                                                            void * t283 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                                            uint64_t t284 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                                            void * t285 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                            uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                            uint64_t t287 = GM_LD(uint64_t, ((uint8_t *)&gm_l29));
                                                                                            if ((uintptr_t)t287 >= (uintptr_t)(t286)) gm_trap_index((uintptr_t)t287, t286, gm_src8kcterbt0p7b, 181, 76);
                                                                                            uint64_t t288 = GM_LD(uint64_t, ((((uint8_t *)t285) + (uintptr_t)t287 * 40) + 8));
                                                                                            uint64_t t289 = gm_l12;
                                                                                            uint64_t t290 = (uintptr_t)t288;
                                                                                            uint64_t t291 = (uintptr_t)t289;
                                                                                            if (t290 > t291 || t291 > (uintptr_t)t284) gm_trap_slice(t290, t291, t284, gm_src8kcterbt0p7b, 181, 72);
                                                                                            uint64_t t292 = ((uintptr_t)t289) - (uintptr_t)t288;
                                                                                            gm_b16_8 t293;
                                                                                            GM_ST(void *, (uint8_t *)&t293, (void *)(((uint8_t *)t283 + (uintptr_t)t288 * 1)));
                                                                                            GM_ST(uintptr_t, (uint8_t *)&t293 + 8, (uintptr_t)(t292));
                                                                                            uint8_t t294 = gm_f_all_white_1b9moim(t293);
                                                                                            gm_l38 = t294;
                                                                                        } else {
                                                                                            gm_l38 = ((uint8_t)0);
                                                                                        }
                                                                                        uint8_t t295 = gm_l38;
                                                                                        gm_l14 = t295;
                                                                                    }
                                                                                    goto gm_lb42;
                                                                                }
gm_lb43:;
                                                                            }
gm_lb42:;
                                                                            goto gm_lb24;
                                                                        }
gm_lb37:;
                                                                    }
                                                                    {
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t296 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t297 = (uint8_t)(t296 == ((uint8_t)57ULL));
                                                                                    if (!t297) {
                                                                                        goto gm_lb48;
                                                                                    }
                                                                                    goto gm_lb47;
                                                                                }
gm_lb48:;
                                                                                {
                                                                                    uint8_t t298 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t299 = (uint8_t)(t298 == ((uint8_t)58ULL));
                                                                                    if (!t299) {
                                                                                        goto gm_lb49;
                                                                                    }
                                                                                    goto gm_lb47;
                                                                                }
gm_lb49:;
                                                                                goto gm_lb46;
                                                                            }
gm_lb47:;
                                                                            gm_l14 = ((uint8_t)1);
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb46:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t300 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t301 = (uint8_t)(t300 == ((uint8_t)59ULL));
                                                                                    if (!t301) {
                                                                                        goto gm_lb52;
                                                                                    }
                                                                                    goto gm_lb51;
                                                                                }
gm_lb52:;
                                                                                {
                                                                                    uint8_t t302 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t303 = (uint8_t)(t302 == ((uint8_t)50ULL));
                                                                                    if (!t303) {
                                                                                        goto gm_lb53;
                                                                                    }
                                                                                    goto gm_lb51;
                                                                                }
gm_lb53:;
                                                                                {
                                                                                    uint8_t t304 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t305 = (uint8_t)(t304 == ((uint8_t)51ULL));
                                                                                    if (!t305) {
                                                                                        goto gm_lb54;
                                                                                    }
                                                                                    goto gm_lb51;
                                                                                }
gm_lb54:;
                                                                                goto gm_lb50;
                                                                            }
gm_lb51:;
                                                                            uint8_t t306 = gm_l3;
                                                                            gm_l14 = t306;
                                                                            gm_l15 = ((uint8_t)1);
                                                                            {
                                                                                {
                                                                                    uint8_t t307 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                                                                                    if (t307) {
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
                                                                                gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 195, 36);
                                                                            }
gm_lb55:;
                                                                            uint8_t t308 = gm_l40;
                                                                            if (t308) {
                                                                                gm_l39 = ((uint8_t)1);
                                                                            } else {
                                                                                void * t309 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                                uint64_t t310 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                                uint64_t t311 = gm_l12;
                                                                                uint64_t t312 = (uintptr_t)((uint64_t)0ULL);
                                                                                uint64_t t313 = (uintptr_t)t311;
                                                                                if (t312 > t313 || t313 > (uintptr_t)t310) gm_trap_slice(t312, t313, t310, gm_src8kcterbt0p7b, 195, 72);
                                                                                uint64_t t314 = ((uintptr_t)t311) - (uintptr_t)((uint64_t)0ULL);
                                                                                gm_b16_8 t315;
                                                                                GM_ST(void *, (uint8_t *)&t315, (void *)(((uint8_t *)t309 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t315 + 8, (uintptr_t)(t314));
                                                                                gm_b16_8 t316 = gm_f_last_line_hk6q5l4(t315);
                                                                                uint8_t t317 = gm_f_all_white_1b9moim(t316);
                                                                                gm_l39 = t317;
                                                                            }
                                                                            uint8_t t318 = gm_l39;
                                                                            gm_l30 = t318;
                                                                            {
                                                                                {
                                                                                    gm_t9qkh0rsooc8d t319 = gm_l26;
                                                                                    uint8_t t320 = GM_LD(uint8_t, (((uint8_t *)&t319) + 0));
                                                                                    uint8_t t321 = (uint8_t)((t320 == ((uint8_t)59ULL)));
                                                                                    if (!t321) {
                                                                                        goto gm_lb59;
                                                                                    }
                                                                                    uint8_t t322 = gm_l30;
                                                                                    if (!t322) {
                                                                                        goto gm_lb59;
                                                                                    }
                                                                                    void * t323 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                                    uint64_t t324 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                                    uint64_t t325 = gm_l13;
                                                                                    uint64_t t326 = (uintptr_t)t325;
                                                                                    uint64_t t327 = (uintptr_t)t324;
                                                                                    if (t326 > t327 || t327 > (uintptr_t)t324) gm_trap_slice(t326, t327, t324, gm_src8kcterbt0p7b, 196, 80);
                                                                                    uint64_t t328 = ((uintptr_t)t324) - (uintptr_t)t325;
                                                                                    gm_b16_8 t329;
                                                                                    GM_ST(void *, (uint8_t *)&t329, (void *)(((uint8_t *)t323 + (uintptr_t)t325 * 1)));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t329 + 8, (uintptr_t)(t328));
                                                                                    gm_t9qkh0rsooc8d t330;
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t330 + 0), ((uint8_t)59ULL));
                                                                                    uint8_t t331 = gm_f_starts_with_non_white_o0cd8c4(t329);
                                                                                    uint8_t t332 = (uint8_t)!t331;
                                                                                    if (!t332) {
                                                                                        goto gm_lb59;
                                                                                    }
                                                                                    gm_l15 = ((uint8_t)0);
                                                                                    goto gm_lb58;
                                                                                }
gm_lb59:;
                                                                            }
gm_lb58:;
                                                                            {
                                                                                {
                                                                                    gm_t9qkh0rsooc8d t333 = gm_l26;
                                                                                    uint8_t t334 = GM_LD(uint8_t, (((uint8_t *)&t333) + 0));
                                                                                    uint8_t t335 = (uint8_t)((t334 == ((uint8_t)59ULL)));
                                                                                    if (!t335) {
                                                                                        goto gm_lb61;
                                                                                    }
                                                                                    gm_t9qkh0rsooc8d t336;
                                                                                    GM_ST(uint8_t, ((uint8_t *)&t336 + 0), ((uint8_t)59ULL));
                                                                                    {
                                                                                        {
                                                                                            uint8_t t337 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                                                            uint8_t t338 = (uint8_t)(t337 == ((uint8_t)3ULL));
                                                                                            if (!t338) {
                                                                                                goto gm_lb63;
                                                                                            }
                                                                                            gm_l41 = ((uint8_t)1);
                                                                                            goto gm_lb62;
                                                                                        }
gm_lb63:;
                                                                                        {
                                                                                            gm_l41 = ((uint8_t)0);
                                                                                            goto gm_lb62;
                                                                                        }
gm_lb64:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 200, 38);
                                                                                    }
gm_lb62:;
                                                                                    uint8_t t339 = gm_l41;
                                                                                    if (!t339) {
                                                                                        goto gm_lb61;
                                                                                    }
                                                                                    uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                    uint8_t t341 = (t340 > ((uint64_t)0ULL));
                                                                                    if (t341) {
                                                                                        void * t342 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                        uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                        uint64_t t344 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                        uint64_t x347 = t344;
                                                                                        uint64_t r345 = (uint64_t)(x347 - ((uint64_t)1ULL)); bool o346 = r345 > x347;
                                                                                        if (o346) gm_trap("integer overflow in `-`", gm_src8kcterbt0p7b, 201, 54);
                                                                                        uint64_t t348 = r345;
                                                                                        if ((uintptr_t)t348 >= (uintptr_t)(t343)) gm_trap_index((uintptr_t)t348, t343, gm_src8kcterbt0p7b, 201, 48);
                                                                                        uint64_t t349 = GM_LD(uint64_t, ((((uint8_t *)t342) + (uintptr_t)t348 * 40) + 8));
                                                                                        uint64_t t350 = gm_l12;
                                                                                        uint8_t t351 = ((t349 == t350));
                                                                                        gm_l42 = t351;
                                                                                    } else {
                                                                                        gm_l42 = ((uint8_t)0);
                                                                                    }
                                                                                    uint8_t t352 = gm_l42;
                                                                                    gm_l14 = t352;
                                                                                    void * t353 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                                                    uint64_t t354 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                                                    uint64_t t355 = gm_l10;
                                                                                    uint64_t r356; bool o357 = __builtin_add_overflow(t355, ((uint64_t)1ULL), &r356);
                                                                                    if (o357) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 202, 41);
                                                                                    uint64_t t358 = r356;
                                                                                    if ((uintptr_t)t358 >= (uintptr_t)(t354)) gm_trap_index((uintptr_t)t358, t354, gm_src8kcterbt0p7b, 202, 36);
                                                                                    uint32_t t359 = GM_LD(uint32_t, (((((uint8_t *)t353) + (uintptr_t)t358 * 48) + 32) + 4));
                                                                                    uint64_t t360 = (uint64_t)t359;
                                                                                    uint64_t t361 = gm_l13;
                                                                                    uint8_t t362 = ((t360 == t361));
                                                                                    gm_l15 = t362;
                                                                                    goto gm_lb60;
                                                                                }
gm_lb61:;
                                                                            }
gm_lb60:;
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb50:;
                                                                    }
                                                                    {
                                                                        {
                                                                            uint8_t t363 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t364 = (uint8_t)(t363 == ((uint8_t)56ULL));
                                                                            if (!t364) {
                                                                                goto gm_lb65;
                                                                            }
                                                                            gm_tf5srh4mp4b3i t365 = gm_l7;
                                                                            uint64_t t366 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                                            gm_tf5srh4mp4b3i t367;
                                                                            GM_ST(uint8_t, (uint8_t *)&t367 + 9, 0);
                                                                            GM_ST(uint16_t, (uint8_t *)&t367 + 10, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&t367 + 12, 0);
                                                                            GM_ST(uint64_t, ((uint8_t *)&t367), t366);
                                                                            ((uint8_t *)&t367)[8] = 1;
                                                                            uint8_t t368 = (!gm_eq7mri15hk78(((uint8_t *)&t365), ((uint8_t *)&t367)));
                                                                            gm_l14 = t368;
                                                                            uint8_t t369 = gm_l14;
                                                                            if (t369) {
                                                                                uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                                                gm_tf5srh4mp4b3i t371;
                                                                                GM_ST(uint8_t, (uint8_t *)&t371 + 9, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&t371 + 10, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&t371 + 12, 0);
                                                                                GM_ST(uint64_t, ((uint8_t *)&t371), t370);
                                                                                ((uint8_t *)&t371)[8] = 1;
                                                                                gm_l43 = t371;
                                                                            } else {
                                                                                gm_tf5srh4mp4b3i t372;
                                                                                memset(&t372, 0, sizeof t372);
                                                                                gm_l43 = t372;
                                                                            }
                                                                            gm_tf5srh4mp4b3i t373 = gm_l43;
                                                                            gm_l7 = t373;
                                                                            gm_b16_8 t374 = gm_l1;
                                                                            uint64_t t375 = gm_l10;
                                                                            uint8_t t376 = gm_f_is_label_colon_rkt3ka8(t374, t375);
                                                                            uint8_t t377 = (uint8_t)!t376;
                                                                            if (t377) {
                                                                                gm_l15 = ((uint8_t)0);
                                                                            }
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb65:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t378 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t379 = (uint8_t)(t378 == ((uint8_t)45ULL));
                                                                                    if (!t379) {
                                                                                        goto gm_lb68;
                                                                                    }
                                                                                    goto gm_lb67;
                                                                                }
gm_lb68:;
                                                                                {
                                                                                    uint8_t t380 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t381 = (uint8_t)(t380 == ((uint8_t)47ULL));
                                                                                    if (!t381) {
                                                                                        goto gm_lb69;
                                                                                    }
                                                                                    goto gm_lb67;
                                                                                }
gm_lb69:;
                                                                                goto gm_lb66;
                                                                            }
gm_lb67:;
                                                                            uint8_t t382 = gm_l22;
                                                                            gm_l14 = t382;
                                                                            uint8_t t383 = gm_l22;
                                                                            uint8_t t384 = (uint8_t)!t383;
                                                                            gm_l15 = t384;
                                                                            uint8_t t385 = gm_l22;
                                                                            gm_l3 = t385;
                                                                            goto gm_lb24;
                                                                        }
gm_lb66:;
                                                                        {
                                                                            uint8_t t386 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t387 = (uint8_t)(t386 == ((uint8_t)46ULL));
                                                                            if (!t387) {
                                                                                goto gm_lb70;
                                                                            }
                                                                            uint8_t t388 = gm_l22;
                                                                            uint8_t t389 = (uint8_t)!t388;
                                                                            if (t389) {
                                                                                gm_l15 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_b16_8 t390 = gm_l1;
                                                                                uint64_t t391 = gm_l10;
                                                                                uint64_t r392; bool o393 = __builtin_add_overflow(t391, ((uint64_t)1ULL), &r392);
                                                                                if (o393) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 223, 50);
                                                                                uint64_t t394 = r392;
                                                                                uint8_t t395 = gm_f_type_follows_2br4pnf(t390, t394);
                                                                                if (t395) {
                                                                                    gm_l14 = ((uint8_t)1);
                                                                                    gm_l15 = ((uint8_t)1);
                                                                                    gm_l3 = ((uint8_t)0);
                                                                                } else {
                                                                                    gm_l14 = ((uint8_t)1);
                                                                                }
                                                                            }
                                                                            goto gm_lb24;
                                                                        }
gm_lb70:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t396 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t397 = (uint8_t)(t396 == ((uint8_t)1ULL));
                                                                                    if (!t397) {
                                                                                        goto gm_lb73;
                                                                                    }
                                                                                    goto gm_lb72;
                                                                                }
gm_lb73:;
                                                                                {
                                                                                    uint8_t t398 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t399 = (uint8_t)(t398 == ((uint8_t)7ULL));
                                                                                    if (!t399) {
                                                                                        goto gm_lb74;
                                                                                    }
                                                                                    goto gm_lb72;
                                                                                }
gm_lb74:;
                                                                                {
                                                                                    uint8_t t400 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t401 = (uint8_t)(t400 == ((uint8_t)9ULL));
                                                                                    if (!t401) {
                                                                                        goto gm_lb75;
                                                                                    }
                                                                                    goto gm_lb72;
                                                                                }
gm_lb75:;
                                                                                goto gm_lb71;
                                                                            }
gm_lb72:;
                                                                            uint8_t t402 = gm_l22;
                                                                            uint8_t t403 = (uint8_t)!t402;
                                                                            gm_l15 = t403;
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb71:;
                                                                    }
                                                                    {
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t404 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t405 = (uint8_t)(t404 == ((uint8_t)48ULL));
                                                                                    if (!t405) {
                                                                                        goto gm_lb78;
                                                                                    }
                                                                                    goto gm_lb77;
                                                                                }
gm_lb78:;
                                                                                {
                                                                                    uint8_t t406 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t407 = (uint8_t)(t406 == ((uint8_t)49ULL));
                                                                                    if (!t407) {
                                                                                        goto gm_lb79;
                                                                                    }
                                                                                    goto gm_lb77;
                                                                                }
gm_lb79:;
                                                                                goto gm_lb76;
                                                                            }
gm_lb77:;
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb76:;
                                                                        {
                                                                            uint8_t t408 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                            uint8_t t409 = (uint8_t)(t408 == ((uint8_t)53ULL));
                                                                            if (!t409) {
                                                                                goto gm_lb80;
                                                                            }
                                                                            gm_l3 = ((uint8_t)1);
                                                                            goto gm_lb24;
                                                                        }
gm_lb80:;
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t410 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t411 = (uint8_t)(t410 == ((uint8_t)68ULL));
                                                                                    if (!t411) {
                                                                                        goto gm_lb83;
                                                                                    }
                                                                                    goto gm_lb82;
                                                                                }
gm_lb83:;
                                                                                {
                                                                                    uint8_t t412 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                                                    uint8_t t413 = (uint8_t)(t412 == ((uint8_t)69ULL));
                                                                                    if (!t413) {
                                                                                        goto gm_lb84;
                                                                                    }
                                                                                    goto gm_lb82;
                                                                                }
gm_lb84:;
                                                                                goto gm_lb81;
                                                                            }
gm_lb82:;
                                                                            void * t414 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                            uint64_t t415 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                            uint64_t t416 = gm_l12;
                                                                            uint64_t t417 = gm_l13;
                                                                            uint64_t t418 = (uintptr_t)t416;
                                                                            uint64_t t419 = (uintptr_t)t417;
                                                                            if (t418 > t419 || t419 > (uintptr_t)t415) gm_trap_slice(t418, t419, t415, gm_src8kcterbt0p7b, 239, 29);
                                                                            uint64_t t420 = ((uintptr_t)t417) - (uintptr_t)t416;
                                                                            gm_b16_8 t421;
                                                                            GM_ST(void *, (uint8_t *)&t421, (void *)(((uint8_t *)t414 + (uintptr_t)t416 * 1)));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t421 + 8, (uintptr_t)(t420));
                                                                            gm_l31 = t421;
                                                                            {
                                                                                {
                                                                                    gm_b16_8 t422 = gm_l31;
                                                                                    gm_b16_8 t423;
                                                                                    GM_ST(void *, (uint8_t *)&t423, (void *)(gm_sm7emfdvcb7c2));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t423 + 8, (uintptr_t)(2));
                                                                                    uint8_t t424 = gm_f_contains_gkki4kq(t422, t423);
                                                                                    uint8_t t425 = (uint8_t)!t424;
                                                                                    if (!t425) {
                                                                                        goto gm_lb86;
                                                                                    }
                                                                                    gm_b16_8 t426 = gm_l31;
                                                                                    gm_tf5srh4mp4b3i t427 = gm_f_index_of_hdeg351(t426, ((uint8_t)10ULL));
                                                                                    gm_l45 = t427;
                                                                                    {
                                                                                        {
                                                                                            uint8_t t428 = (uint8_t)((((uint8_t *)&gm_l45))[8] != 0);
                                                                                            if (t428) {
                                                                                                goto gm_lb88;
                                                                                            }
                                                                                            gm_l44 = ((uint8_t)1);
                                                                                            goto gm_lb87;
                                                                                        }
gm_lb88:;
                                                                                        {
                                                                                            gm_l44 = ((uint8_t)0);
                                                                                            goto gm_lb87;
                                                                                        }
gm_lb89:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 240, 57);
                                                                                    }
gm_lb87:;
                                                                                    uint8_t t429 = gm_l44;
                                                                                    if (!t429) {
                                                                                        goto gm_lb86;
                                                                                    }
                                                                                    gm_t9qkh0rsooc8d t430 = gm_l26;
                                                                                    gm_b16_8 t431 = gm_f_punct_text_ov4r40u(t430);
                                                                                    gm_l19 = t431;
                                                                                    goto gm_lb85;
                                                                                }
gm_lb86:;
                                                                            }
gm_lb85:;
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb81:;
                                                                    }
                                                                    {
                                                                        {
                                                                            gm_l3 = ((uint8_t)0);
                                                                            goto gm_lb24;
                                                                        }
gm_lb90:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 143, 26);
                                                                    }
                                                                }
gm_lb24:;
                                                            }
                                                            {
                                                                goto gm_lb11;
                                                            }
                                                        }
gm_lb23:;
                                                    }
                                                    {
                                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 134, 9);
                                                    }
                                                }
gm_lb11:;
                                            }
                                            {
                                                uint64_t t432 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                                uint8_t t433 = ((t432 == ((uint64_t)0ULL)));
                                                if (t433) {
                                                    void * t434 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                    uint64_t t435 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                    uint64_t t436 = gm_l12;
                                                    uint64_t t437 = gm_l13;
                                                    uint64_t t438 = (uintptr_t)t436;
                                                    uint64_t t439 = (uintptr_t)t437;
                                                    if (t438 > t439 || t439 > (uintptr_t)t435) gm_trap_slice(t438, t439, t435, gm_src8kcterbt0p7b, 246, 33);
                                                    uint64_t t440 = ((uintptr_t)t437) - (uintptr_t)t436;
                                                    gm_b16_8 t441;
                                                    GM_ST(void *, (uint8_t *)&t441, (void *)(((uint8_t *)t434 + (uintptr_t)t436 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t441 + 8, (uintptr_t)(t440));
                                                    gm_l19 = t441;
                                                }
                                                void * t442 = (void *)((uint8_t *)&F.l2);
                                                uint64_t t443 = gm_l12;
                                                uint64_t t444 = gm_l13;
                                                gm_b16_8 t445 = gm_l19;
                                                uint8_t t446 = gm_l14;
                                                uint8_t t447 = gm_l15;
                                                uint8_t t448 = gm_l16;
                                                uint8_t t449 = gm_l17;
                                                uint8_t t450 = gm_l18;
                                                gm_t88jm1dgsmkjs t451;
                                                GM_ST(uint8_t, (uint8_t *)&t451 + 37, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t451 + 38, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t451 + 0), t443);
                                                GM_ST(uint64_t, ((uint8_t *)&t451 + 8), t444);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t451 + 16), t445);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 32), t446);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 33), t447);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 34), t448);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 35), t449);
                                                GM_ST(uint8_t, ((uint8_t *)&t451 + 36), t450);
                                                gm_b0_1 t452 = gm_f_push_n6hbl90_sso7d0d((void *)NULL, cx, NULL, t442, &t451);
                                                if (gm_unw.kind) {
                                                    goto gm_ld92_2;
                                                }
                                                uint64_t t453 = gm_l10;
                                                gm_tf5srh4mp4b3i t454;
                                                GM_ST(uint8_t, (uint8_t *)&t454 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t454 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t454 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t454), t453);
                                                ((uint8_t *)&t454)[8] = 1;
                                                gm_l4 = t454;
                                                goto gm_lb5;
                                            }
                                        }
gm_lb6:;
                                    }
                                    {
                                        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 113, 5);
                                    }
                                }
gm_lb5:;
                            }
gm_lb4:;
                        }
                        {
                            uint64_t t455 = gm_l9;
                            uint64_t t456 = (uint64_t)((uint64_t)t455 + (uint64_t)((uint64_t)1ULL));
                            gm_l9 = t456;
                        }
                    }
                }
gm_lb2:;
            }
            {
                memmove(((uint8_t *)&gm_l32), ((uint8_t *)&F.l2), 40);
            }
        }
        {
            void * t458 = (void *)((uint8_t *)&F.l6);
            gm_f_deinit_d5p9g61(t458);
        }
        {
            void * t460 = (void *)((uint8_t *)&F.l5);
            gm_f_deinit_00kfno3(t460);
        }
        goto gm_ls461;
gm_ld92_2:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t463 = (void *)((uint8_t *)&F.l6);
            gm_f_deinit_d5p9g61(t463);
            gm_unw = gm_saved;
        }
gm_ld92_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t465 = (void *)((uint8_t *)&F.l5);
            gm_f_deinit_00kfno3(t465);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls461:;
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l32), 40);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_label_colon_rkt3ka8(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_label_colon_rkt3ka8 F;
    gm_b16_8 gm_l0; /* toks */
    uint64_t gm_l1; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_t3fcbuehh3bs2 gm_l3;
    gm_b16_8 t9 = gm_l0;
    uint64_t t10 = gm_l1;
    uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)1ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 94, 84);
    uint64_t t13 = r11;
    gm_f_kind_at_lviicpm((void *)&gm_l3, t9, t13);
    {
        {
            {
                {
                    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)2ULL));
                    if (!t15) {
                        goto gm_lb4;
                    }
                    uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                    uint8_t t17 = (uint8_t)(t16 == ((uint8_t)31ULL));
                    if (!t17) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t19 = (uint8_t)(t18 == ((uint8_t)2ULL));
                    if (!t19) {
                        goto gm_lb5;
                    }
                    uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)12ULL));
                    if (!t21) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)2ULL));
                    if (!t23) {
                        goto gm_lb6;
                    }
                    uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)30ULL));
                    if (!t25) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 94, 64);
    }
gm_lb1:;
    uint8_t t26 = gm_l2;
    F.ret = t26;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_is_punct_hnuckjb(const void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) uint8_t gm_f_is_punct_hnuckjb_c(gm_t3fcbuehh3bs2 a0, gm_t9qkh0rsooc8d a1) { return gm_f_is_punct_hnuckjb(&a0, a1); }
extern __attribute__((aligned(4))) void gm_f_kind_at_lviicpm(void *gm_out, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_t3fcbuehh3bs2 gm_f_kind_at_lviicpm_c(gm_b16_8 a0, uint64_t a1) { gm_t3fcbuehh3bs2 gm_r; gm_f_kind_at_lviicpm(&gm_r, a0, a1); return gm_r; }
inline __attribute__((aligned(4))) uint8_t gm_f_starts_type_after_bracke_9p8imef(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_starts_type_after_bracke_9p8imef F;
    gm_t3fcbuehh3bs2 gm_l0; /* next */
    GM_STACK_CHECK_SHALLOW(&F, 58u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l1;
    {
        {
            {
                {
                    uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t14 = (uint8_t)(t13 == ((uint8_t)0ULL));
                    if (!t14) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t16 = (uint8_t)(t15 == ((uint8_t)1ULL));
                    if (!t16) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t18 = (uint8_t)(t17 == ((uint8_t)6ULL));
                    if (!t18) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)2ULL));
                    if (!t20) {
                        goto gm_lb7;
                    }
                    uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)11ULL));
                    if (!t22) {
                        goto gm_lb7;
                    }
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)8ULL));
                    if (!t24) {
                        goto gm_lb8;
                    }
                    uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)45ULL));
                    if (!t26) {
                        goto gm_lb8;
                    }
                    goto gm_lb3;
                }
gm_lb8:;
                {
                    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)8ULL));
                    if (!t28) {
                        goto gm_lb9;
                    }
                    uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)47ULL));
                    if (!t30) {
                        goto gm_lb9;
                    }
                    goto gm_lb3;
                }
gm_lb9:;
                {
                    uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)8ULL));
                    if (!t32) {
                        goto gm_lb10;
                    }
                    uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
                    uint8_t t34 = (uint8_t)(t33 == ((uint8_t)64ULL));
                    if (!t34) {
                        goto gm_lb10;
                    }
                    goto gm_lb3;
                }
gm_lb10:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l1 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l1 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 80, 61);
    }
gm_lb1:;
    uint8_t t35 = gm_l1;
    F.ret = t35;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_starts_type_after_bracke_9p8imef_c(gm_t3fcbuehh3bs2 a0) { return gm_f_starts_type_after_bracke_9p8imef(&a0); }
inline __attribute__((aligned(4))) uint8_t gm_f_tight_paren_keyword_rj4a6k9(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tight_paren_keyword_rj4a6k9 F;
    gm_t9qkh0rsooc8d gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 26u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)11ULL));
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)24ULL));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)27ULL));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)7ULL));
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)22ULL));
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)5ULL));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)3ULL));
    gm_t9qkh0rsooc8d t10;
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)9ULL));
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)14ULL));
    gm_t9qkh0rsooc8d t12;
    GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)21ULL));
    gm_tfh78knfg7urq t13;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t13 + 0), t3);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t13 + 1), t4);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t13 + 2), t5);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t13 + 3), t6);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t13 + 4), t7);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t13 + 5), t8);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t13 + 6), t9);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t13 + 7), t10);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t13 + 8), t11);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t13 + 9), t12);
    uint8_t t14 = 0;
    if (gm_eq2ceic3f8rp(((uint8_t *)&t13) + 0, ((uint8_t *)&t2))) t14 = 1;
    if (gm_eq2ceic3f8rp(((uint8_t *)&t13) + 1, ((uint8_t *)&t2))) t14 = 1;
    if (gm_eq2ceic3f8rp(((uint8_t *)&t13) + 2, ((uint8_t *)&t2))) t14 = 1;
    if (gm_eq2ceic3f8rp(((uint8_t *)&t13) + 3, ((uint8_t *)&t2))) t14 = 1;
    if (gm_eq2ceic3f8rp(((uint8_t *)&t13) + 4, ((uint8_t *)&t2))) t14 = 1;
    if (gm_eq2ceic3f8rp(((uint8_t *)&t13) + 5, ((uint8_t *)&t2))) t14 = 1;
    if (gm_eq2ceic3f8rp(((uint8_t *)&t13) + 6, ((uint8_t *)&t2))) t14 = 1;
    if (gm_eq2ceic3f8rp(((uint8_t *)&t13) + 7, ((uint8_t *)&t2))) t14 = 1;
    if (gm_eq2ceic3f8rp(((uint8_t *)&t13) + 8, ((uint8_t *)&t2))) t14 = 1;
    if (gm_eq2ceic3f8rp(((uint8_t *)&t13) + 9, ((uint8_t *)&t2))) t14 = 1;
    uint8_t t15 = (uint8_t)(t14);
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_tight_paren_prev_p7h76um(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_tight_paren_prev_p7h76um_c(gm_t3fcbuehh3bs2 a0) { return gm_f_tight_paren_prev_p7h76um(&a0); }
__attribute__((aligned(4))) uint8_t gm_f_type_follows_2br4pnf(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_type_follows_2br4pnf F;
    gm_b16_8 gm_l0; /* toks */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* j */
    gm_t3fcbuehh3bs2 gm_l3; /* k1 */
    gm_t3fcbuehh3bs2 gm_l4; /* k2 */
    GM_STACK_CHECK_SHALLOW(&F, 335u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t3fcbuehh3bs2 gm_l5;
    uint8_t gm_l6;
    uint64_t t23 = gm_l1;
    gm_l2 = t23;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t24 = gm_l0;
                uint64_t t25 = gm_l2;
                gm_f_kind_at_lviicpm((void *)&gm_l5, t24, t25);
                {
                    {
                        {
                            {
                                uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t27 = (uint8_t)(t26 == ((uint8_t)0ULL));
                                if (!t27) {
                                    goto gm_lb7;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
                                if (!t29) {
                                    goto gm_lb8;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        F.ret = ((uint8_t)1);
                        goto gm_fret;
                    }
gm_lb5:;
                    {
                        {
                            {
                                uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t31 = (uint8_t)(t30 == ((uint8_t)8ULL));
                                if (!t31) {
                                    goto gm_lb11;
                                }
                                uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)&gm_l5) + 8) + 0));
                                uint8_t t33 = (uint8_t)(t32 == ((uint8_t)45ULL));
                                if (!t33) {
                                    goto gm_lb11;
                                }
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t35 = (uint8_t)(t34 == ((uint8_t)8ULL));
                                if (!t35) {
                                    goto gm_lb12;
                                }
                                uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)&gm_l5) + 8) + 0));
                                uint8_t t37 = (uint8_t)(t36 == ((uint8_t)47ULL));
                                if (!t37) {
                                    goto gm_lb12;
                                }
                                goto gm_lb10;
                            }
gm_lb12:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        uint64_t t38 = gm_l2;
                        uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 65, 54);
                        uint64_t t41 = r39;
                        gm_l2 = t41;
                        goto gm_lb4;
                    }
gm_lb9:;
                    {
                        uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t43 = (uint8_t)(t42 == ((uint8_t)8ULL));
                        if (!t43) {
                            goto gm_lb13;
                        }
                        uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)&gm_l5) + 8) + 0));
                        uint8_t t45 = (uint8_t)(t44 == ((uint8_t)64ULL));
                        if (!t45) {
                            goto gm_lb13;
                        }
                        {
                            gm_b16_8 t46 = gm_l0;
                            uint64_t t47 = gm_l2;
                            uint64_t r48; bool o49 = __builtin_add_overflow(t47, ((uint64_t)1ULL), &r48);
                            if (o49) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 67, 37);
                            uint64_t t50 = r48;
                            gm_f_kind_at_lviicpm((void *)&gm_l3, t46, t50);
                        }
                        {
                            gm_b16_8 t51 = gm_l0;
                            uint64_t t52 = gm_l2;
                            uint64_t r53; bool o54 = __builtin_add_overflow(t52, ((uint64_t)2ULL), &r53);
                            if (o54) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 68, 37);
                            uint64_t t55 = r53;
                            gm_f_kind_at_lviicpm((void *)&gm_l4, t51, t55);
                        }
                        {
                            gm_t9qkh0rsooc8d t56;
                            GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)65ULL));
                            uint8_t t57 = gm_f_is_punct_hnuckjb(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l3)), t56);
                            if (t57) {
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
                        }
                        {
                            {
                                {
                                    gm_t9qkh0rsooc8d t58;
                                    GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)47ULL));
                                    uint8_t t59 = gm_f_is_punct_hnuckjb(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l3)), t58);
                                    if (!t59) {
                                        goto gm_lb15;
                                    }
                                }
                                {
                                    gm_t9qkh0rsooc8d t60;
                                    GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)65ULL));
                                    uint8_t t61 = gm_f_is_punct_hnuckjb(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l4)), t60);
                                    if (!t61) {
                                        goto gm_lb15;
                                    }
                                }
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
gm_lb15:;
                        }
gm_lb14:;
                        {
                            {
                                {
                                    {
                                        uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                        uint8_t t63 = (uint8_t)(t62 == ((uint8_t)3ULL));
                                        if (!t63) {
                                            goto gm_lb19;
                                        }
                                        gm_l6 = ((uint8_t)1);
                                        goto gm_lb18;
                                    }
gm_lb19:;
                                    {
                                        gm_l6 = ((uint8_t)0);
                                        goto gm_lb18;
                                    }
gm_lb20:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 71, 20);
                                }
gm_lb18:;
                                uint8_t t64 = gm_l6;
                                if (!t64) {
                                    goto gm_lb17;
                                }
                                {
                                    gm_t9qkh0rsooc8d t65;
                                    GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)65ULL));
                                    uint8_t t66 = gm_f_is_punct_hnuckjb(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l4)), t65);
                                    if (!t66) {
                                        goto gm_lb17;
                                    }
                                }
                                {
                                    gm_b16_8 t67 = gm_l0;
                                    uint64_t t68 = gm_l2;
                                    uint64_t r69; bool o70 = __builtin_add_overflow(t68, ((uint64_t)3ULL), &r69);
                                    if (o70) gm_trap("integer overflow in `+`", gm_src8kcterbt0p7b, 71, 111);
                                    uint64_t t71 = r69;
                                    gm_t3fcbuehh3bs2 t72;
                                    gm_f_kind_at_lviicpm((void *)&t72, t67, t71);
                                    uint8_t t73 = gm_f_starts_type_after_bracke_9p8imef(&t72);
                                    F.ret = t73;
                                    goto gm_fret;
                                }
                            }
gm_lb17:;
                        }
gm_lb16:;
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
gm_lb13:;
                    {
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
gm_lb21:;
                    gm_trap("no match arm matched the scrutinee", gm_src8kcterbt0p7b, 63, 9);
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
