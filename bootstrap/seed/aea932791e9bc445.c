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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c0hpp5iblvv_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c2tkt0obrcs_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; } gm_c8g6p8jp14b_t;
typedef struct { const void *f0; const void *f1; const void *f2; uint8_t f3[8]; } gm_cf807b860br_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_5_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; } gm_cjfp4khah06_t;
typedef struct { const void *f0; const void *f1; const void *f2; uint8_t f3[8]; } gm_cjlj93gp0or_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cuqbj62gqhf_3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k26087qrbis_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k31gq95hnt3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k34snah9fs3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3907eio7g4_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k400b8lkki5_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k5emj9gp7c2_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k66sf6gvqqo_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kgva4o2upll_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kh0l7tmcc0l_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kh1ssdqq46n_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_khn8fent65f_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klmin0lakrd_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kpagkukn244_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kqfbmlr3820_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kqn03v7t2qt_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_krt0ppukvqv_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ks22s8eoua6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kt5h0kaajkp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kukq3ep6ok2_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kv7ioi2ch31_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; int64_t f1; gm_b16_8 f2; } gm_tqj9esv5ukti3;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_b16_8 f0; gm_tqj9esv5ukti3 f1; } gm_tggvvh3lncvcg;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; } gm_tji6flc1b40vj;
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_tqj9esv5ukti3) == 40 && _Alignof(gm_tqj9esv5ukti3) == 8 && offsetof(gm_tqj9esv5ukti3, f0) == 0 && offsetof(gm_tqj9esv5ukti3, f1) == 16 && offsetof(gm_tqj9esv5ukti3, f2) == 24, "layout of `Doc`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tggvvh3lncvcg) == 56 && _Alignof(gm_tggvvh3lncvcg) == 8 && offsetof(gm_tggvvh3lncvcg, f0) == 0 && offsetof(gm_tggvvh3lncvcg, f1) == 16, "layout of `(key: string, value: Doc)`");
_Static_assert(sizeof(gm_tji6flc1b40vj) == 56 && _Alignof(gm_tji6flc1b40vj) == 8 && offsetof(gm_tji6flc1b40vj, f0) == 0 && offsetof(gm_tji6flc1b40vj, f1) == 16 && offsetof(gm_tji6flc1b40vj, f2) == 32, "layout of `TreeEntry`");
struct gm_fr_align_offset_6351vnc {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_arena_alloc_g7r00vv {
    gm_frame h;
    void * ret;
};
struct gm_fr_arena_resize_844cj01 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_check_link_chains_sttldqn {
    gm_frame h;
    gm_tji6flc1b40vj l4; /* e */
    gm_trqfvmjtt4sij l6; /* dir */
    gm_tl572d7579hns ret;
    gm_b0_1 w1;
};
struct gm_fr_chunk_alloc_1eqlbf2 {
    gm_frame h;
    void * ret;
};
struct gm_fr_did_close_f9lpcgi {
    gm_frame h;
    gm_b16_8 l5; /* dir */
    gm_trqfvmjtt4sij l8; /* old */
    gm_trqfvmjtt4sij l9; /* others */
    gm_b0_1 ret;
    gm_b0_1 w0;
};
struct gm_fr_dir_of_ho73hue {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_for_body_2n758ft {
    gm_frame h;
    gm_tggvvh3lncvcg l0; /* <item> */
    gm_tggvvh3lncvcg l1; /* kv */
    gm_b0_1 ret;
};
struct gm_fr_for_body_545055n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_uffukrf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_track_resize_3vjj8df {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_watched_files_changed_qvnrc63 {
    gm_frame h;
    void * l0; /* srv */
    gm_b0_1 ret;
    gm_b0_1 w1;
};
gm_t3mf58gv9kf3n gm_dt3t1u951rul_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dt3t1u951rul_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_align_offset_6351vnc(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void * gm_f_arena_alloc_g7r00vv(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_arena_free_sue7vih(void * a0, void * a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) uint8_t gm_f_arena_resize_844cj01(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_chunk_alloc_1eqlbf2(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) uint8_t gm_f_chunk_resize_cg5k3mt(void * a0, void * a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dir_of_ho73hue(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_1198uu1(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_2n758ft(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_545055n(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_6ngvuvq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_ivv15ad_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_kocuepv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_qbokh49(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_sbqhuk0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_uffukrf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vk8f3f9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void * gm_f_new_chunk_alloc_rejccuh(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_parent_lk0iero(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) void * gm_f_track_alloc_ef9b553(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_track_free_n3n5osq(void * a0, void * a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) uint8_t gm_f_track_resize_3vjj8df(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4);
extern const gm_c0hpp5iblvv_t gm_c0hpp5iblvv[1] __attribute__((aligned(8)));
extern const uint8_t gm_c0kusmujroj[11] __attribute__((aligned(1)));
extern const uint8_t gm_c0ocv2md26k[9] __attribute__((aligned(1)));
extern const uint8_t gm_c1raaavlpm2[10] __attribute__((aligned(1)));
extern const uint8_t gm_c1ud45er2tv[1] __attribute__((aligned(1)));
extern const uint8_t gm_c2epg969h47[10] __attribute__((aligned(1)));
extern const uint8_t gm_c2gnvqjl56t[4] __attribute__((aligned(1)));
extern const gm_c2tkt0obrcs_t gm_c2tkt0obrcs[1] __attribute__((aligned(8)));
extern const uint8_t gm_c3cqogkkf9j[24] __attribute__((aligned(1)));
extern const uint8_t gm_c3d8jcfsnkq[70] __attribute__((aligned(1)));
extern const uint8_t gm_c3dp4bqluig[18] __attribute__((aligned(1)));
extern const uint8_t gm_c424ee56lh7[16] __attribute__((aligned(1)));
extern const uint8_t gm_c43le3enhbn[4] __attribute__((aligned(1)));
extern const uint8_t gm_c48ipuo8vmf[14] __attribute__((aligned(1)));
extern const uint8_t gm_c4tkno4ihu4[3] __attribute__((aligned(1)));
extern const uint8_t gm_c4ubmrpfh4t[7] __attribute__((aligned(1)));
extern const uint8_t gm_c5bj8e9l5cd[23] __attribute__((aligned(1)));
extern const uint8_t gm_c5d5dpaoamk[17] __attribute__((aligned(1)));
extern const uint8_t gm_c5gnvho9b55[9] __attribute__((aligned(1)));
extern const uint8_t gm_c5vp9usq9ge[1] __attribute__((aligned(1)));
extern const uint8_t gm_c6m8tnj6ja2[3] __attribute__((aligned(1)));
extern const uint8_t gm_c741neqb2fg[3] __attribute__((aligned(1)));
extern const uint8_t gm_c7eeuhrqkm5[6] __attribute__((aligned(1)));
extern const uint8_t gm_c7jg7fig0r2[2] __attribute__((aligned(1)));
extern const uint8_t gm_c7jprn4g843[15] __attribute__((aligned(1)));
extern const uint8_t gm_c80p5mhi0ok[19] __attribute__((aligned(1)));
extern const uint8_t gm_c866866ffqn[5] __attribute__((aligned(1)));
extern const gm_c8g6p8jp14b_t gm_c8g6p8jp14b[1] __attribute__((aligned(8)));
extern const uint8_t gm_c8je55vlhur[2] __attribute__((aligned(1)));
extern const uint8_t gm_c94f79219o3[15] __attribute__((aligned(1)));
extern const uint8_t gm_c9iphsls2hj[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9j710of7ks[5] __attribute__((aligned(1)));
extern const uint8_t gm_cacj17ag0b7[10] __attribute__((aligned(1)));
extern const uint8_t gm_cb1eaa43mol[1] __attribute__((aligned(1)));
extern const uint8_t gm_cb3qhlsrklq[6] __attribute__((aligned(1)));
extern const uint8_t gm_cb4lj9n3a3k[13] __attribute__((aligned(1)));
extern const uint8_t gm_cb60tlkkq8o[152] __attribute__((aligned(8)));
extern const uint8_t gm_cbn861ibr84[7] __attribute__((aligned(1)));
extern const uint8_t gm_cbqocsf2pnm[107] __attribute__((aligned(1)));
extern const uint8_t gm_cbtper857fo[17] __attribute__((aligned(1)));
extern const uint8_t gm_ccln5rkhiat[4] __attribute__((aligned(1)));
extern const uint8_t gm_cco062q8kvm[8] __attribute__((aligned(1)));
extern const uint8_t gm_cd12rt6844u[18] __attribute__((aligned(1)));
extern const uint8_t gm_cd7daps8pg4[15] __attribute__((aligned(1)));
extern const uint8_t gm_cd9mm471scg[5] __attribute__((aligned(1)));
extern const uint8_t gm_cdmg1tph9ts[4] __attribute__((aligned(1)));
extern const uint8_t gm_cdvqet46qb2[2005] __attribute__((aligned(1)));
extern const uint8_t gm_cen8idnq6iv[6] __attribute__((aligned(1)));
extern const uint8_t gm_ces6fgg0cv3[16] __attribute__((aligned(1)));
extern const uint8_t gm_cesopfmvbio[12] __attribute__((aligned(1)));
extern const uint8_t gm_cf36eeqbs3g[49] __attribute__((aligned(1)));
extern const gm_cf807b860br_t gm_cf807b860br[1] __attribute__((aligned(8)));
extern const uint8_t gm_cfl6qoievuv[20] __attribute__((aligned(1)));
extern const uint8_t gm_cfqivb53385[17] __attribute__((aligned(1)));
extern const uint8_t gm_cfrlu86gp47[6] __attribute__((aligned(1)));
extern const uint8_t gm_cfrmv39c8o8[5] __attribute__((aligned(1)));
extern const uint8_t gm_cg59ak5330k[6] __attribute__((aligned(1)));
extern const uint8_t gm_cgirn24ed2c[14] __attribute__((aligned(1)));
extern const uint8_t gm_cgnn9n3q0cc[4] __attribute__((aligned(1)));
extern const uint8_t gm_cgsatlrqc4j[3] __attribute__((aligned(1)));
extern const gm_cgsmfcq937e_5_t gm_cgsmfcq937e_5[1] __attribute__((aligned(8)));
extern const uint8_t gm_ch67n353dt1[7] __attribute__((aligned(1)));
extern const uint8_t gm_chilp0vdgae[9] __attribute__((aligned(1)));
extern const uint8_t gm_chsnc6dou61[8] __attribute__((aligned(1)));
extern const uint8_t gm_ci2bsuuehi1[10] __attribute__((aligned(1)));
extern const uint8_t gm_cicb9ras0qv[18] __attribute__((aligned(1)));
extern const uint8_t gm_cie17hi13a7[4] __attribute__((aligned(1)));
extern const uint8_t gm_cikd8t8lnf8[12] __attribute__((aligned(1)));
extern const uint8_t gm_cj4ge4vvlni[5] __attribute__((aligned(1)));
extern const uint8_t gm_cjf2gvuseof[9] __attribute__((aligned(1)));
extern const gm_cjfp4khah06_t gm_cjfp4khah06[1] __attribute__((aligned(8)));
extern const gm_cjlj93gp0or_t gm_cjlj93gp0or[1] __attribute__((aligned(8)));
extern const uint8_t gm_cjnbk2fbr2e[8] __attribute__((aligned(1)));
extern const uint8_t gm_ck2frdf39i7[5] __attribute__((aligned(1)));
extern const uint8_t gm_ck9qpls5vrv[9] __attribute__((aligned(1)));
extern const uint8_t gm_ckd0qcgkqo7[10] __attribute__((aligned(1)));
extern const uint8_t gm_ckl58ng162d[11] __attribute__((aligned(1)));
extern const uint8_t gm_ckn1choh3ui[25] __attribute__((aligned(1)));
extern const uint8_t gm_cl3ie33v28f[13] __attribute__((aligned(1)));
extern const uint8_t gm_cl8hovnsi4r[23] __attribute__((aligned(1)));
extern const uint8_t gm_cljjq32ls15[14] __attribute__((aligned(1)));
extern const uint8_t gm_cm28q1m1sc8[16] __attribute__((aligned(1)));
extern const uint8_t gm_cmb1h2b437i[32] __attribute__((aligned(1)));
extern const uint8_t gm_cmrccheoa4g[15] __attribute__((aligned(1)));
extern const uint8_t gm_cn310b14djj[5] __attribute__((aligned(1)));
extern const uint8_t gm_cnh2d0nosf9[2] __attribute__((aligned(1)));
extern const uint8_t gm_cnhi7dssba7[67] __attribute__((aligned(1)));
extern const uint8_t gm_cnhrauogfog[16] __attribute__((aligned(1)));
extern const uint8_t gm_cnlq7csqqrf[1] __attribute__((aligned(8)));
extern const uint8_t gm_cnq0djcpaes[4] __attribute__((aligned(1)));
extern const uint8_t gm_cpecumkt52i[21] __attribute__((aligned(1)));
extern const uint8_t gm_cpg09psakre[21] __attribute__((aligned(1)));
extern const uint8_t gm_cpgkkof10tf[8] __attribute__((aligned(1)));
extern const uint8_t gm_cpmbjagmtam[11] __attribute__((aligned(1)));
extern const uint8_t gm_cqghk0mki30[43] __attribute__((aligned(1)));
extern const uint8_t gm_crbh1vua48e[3] __attribute__((aligned(1)));
extern const uint8_t gm_crkhlcu8o6e[14] __attribute__((aligned(1)));
extern const uint8_t gm_crr0lcslqi7[7] __attribute__((aligned(1)));
extern const uint8_t gm_cs6huovr9du[46] __attribute__((aligned(1)));
extern const uint8_t gm_csli7qdg0uk[7] __attribute__((aligned(1)));
extern const uint8_t gm_css0is294pa[5] __attribute__((aligned(1)));
extern const uint8_t gm_csugnm93cnb[6] __attribute__((aligned(1)));
extern const uint8_t gm_ct1u4118g6b[18] __attribute__((aligned(1)));
extern const uint8_t gm_cu2unpvj75n[20] __attribute__((aligned(1)));
extern const uint8_t gm_cud9gggeslo[17] __attribute__((aligned(1)));
extern const uint8_t gm_cul3e2cnjhd[13] __attribute__((aligned(1)));
extern const uint8_t gm_cung1lh2p91[18] __attribute__((aligned(1)));
extern const gm_cuqbj62gqhf_3_t gm_cuqbj62gqhf_3[1] __attribute__((aligned(8)));
extern const uint8_t gm_cuv09j9r1q6[22] __attribute__((aligned(1)));
extern const uint8_t gm_cv0he7cs43q[14] __attribute__((aligned(1)));
extern const uint8_t gm_cv5npqnefda[6] __attribute__((aligned(1)));
extern const uint8_t gm_cvnr64c3pok[23] __attribute__((aligned(1)));
extern const uint8_t gm_cvsnfge83gk[17] __attribute__((aligned(1)));
extern void *const gm_hd3t1u951rul[];
extern void *const gm_hl0rnfda8el8_sso7d0d[];
extern void *const gm_hl1dff3qu660[];
extern void *const gm_hl5l4hothoad[];
extern void *const gm_hl7rod30noq3_sso7d0d[];
extern void *const gm_hl9njjuoe6v6_sso7d0d[];
extern void *const gm_hlesi65u7h1t[];
extern void *const gm_hli6tjrorh02[];
extern void *const gm_hlinnrcqopuj_sso7d0d[];
extern void *const gm_hlm9jcccmpr5[];
extern void *const gm_hltts3assvi4_sso7d0d[];
extern const gm_k26087qrbis_t gm_k26087qrbis[1] __attribute__((aligned(8)));
extern const gm_k31gq95hnt3_t gm_k31gq95hnt3[1] __attribute__((aligned(8)));
extern const gm_k34snah9fs3_t gm_k34snah9fs3[1] __attribute__((aligned(8)));
extern const gm_k3907eio7g4_t gm_k3907eio7g4[1] __attribute__((aligned(8)));
extern const gm_k400b8lkki5_t gm_k400b8lkki5[1] __attribute__((aligned(8)));
extern const gm_k5emj9gp7c2_t gm_k5emj9gp7c2[1] __attribute__((aligned(8)));
extern const gm_k66sf6gvqqo_t gm_k66sf6gvqqo[1] __attribute__((aligned(8)));
extern const gm_kgva4o2upll_t gm_kgva4o2upll[1] __attribute__((aligned(8)));
extern const gm_kh0l7tmcc0l_t gm_kh0l7tmcc0l[1] __attribute__((aligned(8)));
extern const gm_kh1ssdqq46n_t gm_kh1ssdqq46n[1] __attribute__((aligned(8)));
extern const gm_khn8fent65f_t gm_khn8fent65f[1] __attribute__((aligned(8)));
extern const gm_klmin0lakrd_t gm_klmin0lakrd[1] __attribute__((aligned(8)));
extern const gm_kpagkukn244_t gm_kpagkukn244[1] __attribute__((aligned(8)));
extern const gm_kqfbmlr3820_t gm_kqfbmlr3820[1] __attribute__((aligned(8)));
extern const gm_kqn03v7t2qt_t gm_kqn03v7t2qt[1] __attribute__((aligned(8)));
extern const gm_krt0ppukvqv_t gm_krt0ppukvqv[1] __attribute__((aligned(8)));
extern const gm_ks22s8eoua6_t gm_ks22s8eoua6[1] __attribute__((aligned(8)));
extern const gm_kt5h0kaajkp_t gm_kt5h0kaajkp[1] __attribute__((aligned(8)));
extern const gm_kukq3ep6ok2_t gm_kukq3ep6ok2[1] __attribute__((aligned(8)));
extern const gm_kv7ioi2ch31_t gm_kv7ioi2ch31[1] __attribute__((aligned(8)));
extern const uint8_t gm_s0116oq3lk1rs[4];
extern const uint8_t gm_s01fuch54uo3k[11];
extern const uint8_t gm_s01tfkbjoijgc[23];
extern const uint8_t gm_s02ru83e3fffc[3];
extern const uint8_t gm_s05c73jqfofl4[10];
extern const uint8_t gm_s06sbklusedgl[5];
extern const uint8_t gm_s07iqjq52hems[5];
extern const uint8_t gm_s0886ibkvne07[52];
extern const uint8_t gm_s0ajsem4h8nft[58];
extern const uint8_t gm_s0aneu91t6tns[27];
extern const uint8_t gm_s0b795193rvs2[7];
extern const uint8_t gm_s0d1hchv6cdbo[11];
extern const uint8_t gm_s0d8prec7uqsp[12];
extern const uint8_t gm_s0dggtblbl7jq[30];
extern const uint8_t gm_s0dtioet3p4f6[23];
extern const uint8_t gm_s0e76rd0o4f53[26];
extern const uint8_t gm_s0g8veu8021ch[3];
extern const uint8_t gm_s0i05enq0tmg0[44];
extern const uint8_t gm_s0iqiubfm7e7e[7];
extern const uint8_t gm_s0j9p1q607a2j[4];
extern const uint8_t gm_s0l75mf1mte37[70];
extern const uint8_t gm_s0lfqktv89fgs[61];
extern const uint8_t gm_s0lp1t3ib9nap[69];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0mph2pjoa3np[17];
extern const uint8_t gm_s0nkgagpnq9jc[58];
extern const uint8_t gm_s0of5gcf1i7ic[29];
extern const uint8_t gm_s0r71f5repum2[21];
extern const uint8_t gm_s0rme3mhdbdsd[13];
extern const uint8_t gm_s0rru461jb8nu[7];
extern const uint8_t gm_s0sivi9n1gpid[74];
extern const uint8_t gm_s0thiorolmqbb[14];
extern const uint8_t gm_s0ugop4l95o1j[6];
extern const uint8_t gm_s104g112fsi3t[3];
extern const uint8_t gm_s148evlodt315[18];
extern const uint8_t gm_s16mf4cvajh59[13];
extern const uint8_t gm_s19m2tlro6kap[45];
extern const uint8_t gm_s1a1820qk5dro[23];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1b2h3bb9to0f[10];
extern const uint8_t gm_s1bpuqd44lur7[7];
extern const uint8_t gm_s1csgs22c4bhh[13];
extern const uint8_t gm_s1de3v91lp97g[106];
extern const uint8_t gm_s1ft2nrvnhcbp[10];
extern const uint8_t gm_s1g69u68g0ra5[3];
extern const uint8_t gm_s1h6moflekgjg[15];
extern const uint8_t gm_s1i48s61oiget[34];
extern const uint8_t gm_s1i6nhfib8r9u[11];
extern const uint8_t gm_s1j5pceke7iuk[5];
extern const uint8_t gm_s1karb2397v3p[20];
extern const uint8_t gm_s1mpnj2pft90s[13];
extern const uint8_t gm_s1npdmp5jibd9[94];
extern const uint8_t gm_s1o7nhldolqsg[10];
extern const uint8_t gm_s1oiqt105ulvb[20];
extern const uint8_t gm_s1olfuo31ml9r[64];
extern const uint8_t gm_s1p9digtc20ub[7];
extern const uint8_t gm_s1ummgt1d548m[12];
extern const uint8_t gm_s1vcu5tk6vbma[67];
extern const uint8_t gm_s2053hhvf16fm[2];
extern const uint8_t gm_s21hldp50but8[3];
extern const uint8_t gm_s227dnd7n32vg[12];
extern const uint8_t gm_s25tpihkedo40[12];
extern const uint8_t gm_s26c80h2pm6a7[26];
extern const uint8_t gm_s27qdg2qrqsr9[25];
extern const uint8_t gm_s28ggq4c4bg4u[32];
extern const uint8_t gm_s2ao0ve9u4e6q[43];
extern const uint8_t gm_s2aov9df7ef50[53];
extern const uint8_t gm_s2bo5kbkkvas2[11];
extern const uint8_t gm_s2bp4nvcgkqlc[13];
extern const uint8_t gm_s2c24uim36k06[36];
extern const uint8_t gm_s2c267emk2nni[6];
extern const uint8_t gm_s2ct6k0fls3pb[12];
extern const uint8_t gm_s2f3c99unt0e2[10];
extern const uint8_t gm_s2f5ea3l0ep8h[9];
extern const uint8_t gm_s2g22j1o1t23e[4];
extern const uint8_t gm_s2ha7brjf2gmp[7];
extern const uint8_t gm_s2jlhlq33qoal[12];
extern const uint8_t gm_s2kg2oqqdqf2r[23];
extern const uint8_t gm_s2kg96lb0hss7[28];
extern const uint8_t gm_s2l500n2vri8f[77];
extern const uint8_t gm_s2lldqflqcpmt[3];
extern const uint8_t gm_s2nmq6ak9nl9d[5];
extern const uint8_t gm_s2s14jtsb4380[21];
extern const uint8_t gm_s2sodn6uclrlt[63];
extern const uint8_t gm_s2t76n49oig9f[52];
extern const uint8_t gm_s2u46tincrqmv[25];
extern const uint8_t gm_s2urait735ofq[5];
extern const uint8_t gm_s2v8uomf8pkfv[13];
extern const uint8_t gm_s302tqgcs0oai[49];
extern const uint8_t gm_s3123vvv2kgff[20];
extern const uint8_t gm_s33h2lce46bnm[9];
extern const uint8_t gm_s34sbia23trj3[3];
extern const uint8_t gm_s35u3nlsc2qa0[27];
extern const uint8_t gm_s38jl7kelm73v[19];
extern const uint8_t gm_s39bdeo03pq18[9];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s3d0v42kavhv7[19];
extern const uint8_t gm_s3d3pns6au9om[61];
extern const uint8_t gm_s3dhhc4laniae[22];
extern const uint8_t gm_s3f8u490f8neh[31];
extern const uint8_t gm_s3gnqv0up712m[61];
extern const uint8_t gm_s3hinmnodmkmv[21];
extern const uint8_t gm_s3jee7k0fg1iu[60];
extern const uint8_t gm_s3kumt3nslbnp[9];
extern const uint8_t gm_s3la5l2o2cgbq[43];
extern const uint8_t gm_s3m5ql5voef28[6];
extern const uint8_t gm_s3mbo1s262isg[14];
extern const uint8_t gm_s3ml7p21f55q7[14];
extern const uint8_t gm_s3ng5nguvd452[5];
extern const uint8_t gm_s3nnnhoq632g4[14];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3p65h6c1goi8[8];
extern const uint8_t gm_s3pj34lce6rqp[10];
extern const uint8_t gm_s3plkb3in5251[9];
extern const uint8_t gm_s3s50a53ci7rk[7];
extern const uint8_t gm_s3s76fqo1a9jk[24];
extern const uint8_t gm_s3tfok7urjm2v[8];
extern const uint8_t gm_s41uc8v0dkl4a[15];
extern const uint8_t gm_s433110cvrv0u[5];
extern const uint8_t gm_s44unipo34g8t[20];
extern const uint8_t gm_s45i8231l5fma[10];
extern const uint8_t gm_s47db08p2n3lj[3];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4bv7heri08lj[24];
extern const uint8_t gm_s4c7f91rnr4b5[7];
extern const uint8_t gm_s4dun9lv4h66e[4];
extern const uint8_t gm_s4h6hphsrrhvo[14];
extern const uint8_t gm_s4kkkhvf6hmku[30];
extern const uint8_t gm_s4l8gsliehera[17];
extern const uint8_t gm_s4mghosb8ogmj[56];
extern const uint8_t gm_s4minps7q6ask[13];
extern const uint8_t gm_s4mqk7h9f98g3[30];
extern const uint8_t gm_s4oil3epcv041[3];
extern const uint8_t gm_s4ujp5fsfjtut[8];
extern const uint8_t gm_s4v9747a9b85a[11];
extern const uint8_t gm_s4vnlpe2ovpj8[6];
extern const uint8_t gm_s50b6ntdra4ac[51];
extern const uint8_t gm_s50qkjucptpgl[8];
extern const uint8_t gm_s51jnn7biksj8[68];
extern const uint8_t gm_s52hm3rkbnj6g[71];
extern const uint8_t gm_s52ntohgadejq[12];
extern const uint8_t gm_s52od60hi0cpi[21];
extern const uint8_t gm_s541gi95epov5[25];
extern const uint8_t gm_s542rn9shphg8[16];
extern const uint8_t gm_s55ncecttah5f[69];
extern const uint8_t gm_s57nltf5qe9ik[35];
extern const uint8_t gm_s57rgvjb5mj5a[8];
extern const uint8_t gm_s5a6hd5ouael9[37];
extern const uint8_t gm_s5bfofp3bg4br[9];
extern const uint8_t gm_s5detsdj9r6dm[25];
extern const uint8_t gm_s5g0cpgo64peg[104];
extern const uint8_t gm_s5ie9tn1qnf6v[9];
extern const uint8_t gm_s5iqbpk190ist[14];
extern const uint8_t gm_s5k0vuc678fh1[8];
extern const uint8_t gm_s5lqhiu2bn6of[8];
extern const uint8_t gm_s5ndb61nne1fg[58];
extern const uint8_t gm_s5rf946siff22[29];
extern const uint8_t gm_s62npeoe57a9h[12];
extern const uint8_t gm_s65dghs61r7cp[13];
extern const uint8_t gm_s66b184memqnd[4];
extern const uint8_t gm_s677r76pa1oks[7];
extern const uint8_t gm_s67lg9pjq86ie[55];
extern const uint8_t gm_s68uiiatavvqh[18];
extern const uint8_t gm_s6aq8jknpl0n5[27];
extern const uint8_t gm_s6clc0pmaeksj[18];
extern const uint8_t gm_s6cqm29rvps01[94];
extern const uint8_t gm_s6f3urtqqu41d[16];
extern const uint8_t gm_s6fmmm148r6o3[12];
extern const uint8_t gm_s6g8mt9e5cjjr[11];
extern const uint8_t gm_s6gohqbjroq8g[13];
extern const uint8_t gm_s6jlko9gsl7im[26];
extern const uint8_t gm_s6kdp6nkaj7o9[12];
extern const uint8_t gm_s6m88j5u3flig[6];
extern const uint8_t gm_s6mvc5jp4o5mi[30];
extern const uint8_t gm_s6n2mkqhnsjpk[10];
extern const uint8_t gm_s6n54ifc6n4r8[13];
extern const uint8_t gm_s6pb2ldmg3it9[10];
extern const uint8_t gm_s6pe06l7iops0[5];
extern const uint8_t gm_s6qbnfe2f321h[4];
extern const uint8_t gm_s6s4ngfaj87vv[5];
extern const uint8_t gm_s6sdj2gjsdah5[18];
extern const uint8_t gm_s6t4r831mukdr[3];
extern const uint8_t gm_s6tdh0p5an5le[51];
extern const uint8_t gm_s6tn8kl12f5ru[27];
extern const uint8_t gm_s6unagr666v56[22];
extern const uint8_t gm_s70j71mp70pdq[14];
extern const uint8_t gm_s71712nhgrg2u[15];
extern const uint8_t gm_s72tasmt4pg49[26];
extern const uint8_t gm_s73f72842a67m[45];
extern const uint8_t gm_s74v1q63ilf9i[122];
extern const uint8_t gm_s75gqsar0656b[50];
extern const uint8_t gm_s76hg0po5usup[9];
extern const uint8_t gm_s76i2uidi0pjj[54];
extern const uint8_t gm_s77ek30pr0obt[70];
extern const uint8_t gm_s786i8duem00q[27];
extern const uint8_t gm_s78m6s8sukfpa[13];
extern const uint8_t gm_s797e8kr2a9qh[14];
extern const uint8_t gm_s799mjibj8396[10];
extern const uint8_t gm_s7d1d0uk71q3u[19];
extern const uint8_t gm_s7fv5tf6qbjpq[14];
extern const uint8_t gm_s7h9qsm54pb7m[6];
extern const uint8_t gm_s7i7uukpl183c[4];
extern const uint8_t gm_s7ifc1fku673p[5];
extern const uint8_t gm_s7k8f7o7360hv[7];
extern const uint8_t gm_s7kegmslujo7o[14];
extern const uint8_t gm_s7nnecs6i9eki[41];
extern const uint8_t gm_s7o7e6piqr3hn[14];
extern const uint8_t gm_s7o8vapurd6a7[12];
extern const uint8_t gm_s7r1917rmmif7[21];
extern const uint8_t gm_s7ri8monh3c4h[8];
extern const uint8_t gm_s7st0fkehmujt[69];
extern const uint8_t gm_s7tgpca9g8npn[11];
extern const uint8_t gm_s7unnudd0kkri[14];
extern const uint8_t gm_s7uql3407tind[10];
extern const uint8_t gm_s81r46mpa8ra9[29];
extern const uint8_t gm_s846hbv2ad5li[17];
extern const uint8_t gm_s86s8nstj5qij[54];
extern const uint8_t gm_s872048h9ttis[26];
extern const uint8_t gm_s87p55h1isc6m[6];
extern const uint8_t gm_s8abg3vemofr6[4];
extern const uint8_t gm_s8dbdqj1sqibj[3];
extern const uint8_t gm_s8e8ocemetg0f[41];
extern const uint8_t gm_s8eis4410oprq[21];
extern const uint8_t gm_s8eoogq65pabj[44];
extern const uint8_t gm_s8f0u3tjempi4[53];
extern const uint8_t gm_s8gtcifve79ai[9];
extern const uint8_t gm_s8hh4pp2rpnlj[43];
extern const uint8_t gm_s8ivf1umlv72j[42];
extern const uint8_t gm_s8m8lg034q48k[23];
extern const uint8_t gm_s8o02uqif44j4[112];
extern const uint8_t gm_s8ok0gll25gsd[38];
extern const uint8_t gm_s8om3gihgkru8[8];
extern const uint8_t gm_s8p032eorpf80[3];
extern const uint8_t gm_s8ph5bt10ogvd[10];
extern const uint8_t gm_s8qpjmalo4drt[13];
extern const uint8_t gm_s8qs8rpj34te9[28];
extern const uint8_t gm_s8tadn8f0l2a8[21];
extern const uint8_t gm_s8tcfoh4csv95[21];
extern const uint8_t gm_s8tq0rdmthkth[16];
extern const uint8_t gm_s8u6lv8hq3sn2[23];
extern const uint8_t gm_s8ue7na9eegfa[7];
extern const uint8_t gm_s91vt5u8rghg3[3];
extern const uint8_t gm_s920j0georape[5];
extern const uint8_t gm_s927d308r5uo5[6];
extern const uint8_t gm_s948vtbtkq957[32];
extern const uint8_t gm_s9646k6ls9lbt[51];
extern const uint8_t gm_s9659cpb4brmg[36];
extern const uint8_t gm_s98a5ud3vqhvr[85];
extern const uint8_t gm_s99scb3gc7vkm[29];
extern const uint8_t gm_s9a0n41a8i82u[4];
extern const uint8_t gm_s9aatfmgqhb47[7];
extern const uint8_t gm_s9ab1ohnfcjkc[6];
extern const uint8_t gm_s9agk8q084c5k[8];
extern const uint8_t gm_s9b7nekk74u38[3];
extern const uint8_t gm_s9b8bk12k1acq[53];
extern const uint8_t gm_s9blr7hh7gofq[54];
extern const uint8_t gm_s9bnhibq0fug8[5];
extern const uint8_t gm_s9cg9729snds3[14];
extern const uint8_t gm_s9cjm4ukt630q[27];
extern const uint8_t gm_s9d2uvo0cndd7[4];
extern const uint8_t gm_s9f47s6tkuln3[42];
extern const uint8_t gm_s9j4gjjc4pmge[41];
extern const uint8_t gm_s9jd8cvhje3jm[26];
extern const uint8_t gm_s9kclu2dkmivs[24];
extern const uint8_t gm_s9q38m4ka466q[32];
extern const uint8_t gm_s9qbs07c2ca5q[5];
extern const uint8_t gm_s9qh8a4q89apd[18];
extern const uint8_t gm_s9sfk4cm0i8u4[8];
extern const uint8_t gm_s9tdiht68h68o[4];
extern const uint8_t gm_s9u1dek1h1q8t[5];
extern const uint8_t gm_s9u3cqhrfmcru[13];
extern const uint8_t gm_s9vg8k4mbj38f[22];
extern const uint8_t gm_sa09bp3uo6b22[25];
extern const uint8_t gm_sa0kbl9vbckel[8];
extern const uint8_t gm_sa132smnv97ed[4];
extern const uint8_t gm_sa26g0ksgdkma[10];
extern const uint8_t gm_sa53epbg9iarq[10];
extern const uint8_t gm_sa5jkah09l2ke[20];
extern const uint8_t gm_sa5kad76tohle[3];
extern const uint8_t gm_sa5lo120id503[26];
extern const uint8_t gm_sa5t0l8iu2ukd[3];
extern const uint8_t gm_sa6mes8ijqmmk[30];
extern const uint8_t gm_sa8k1i3b5phk8[24];
extern const uint8_t gm_sab3up0q2ufi2[37];
extern const uint8_t gm_sabu5uehm65n2[22];
extern const uint8_t gm_sacmu7hr5dknu[88];
extern const uint8_t gm_sad9qq5tf3nqa[36];
extern const uint8_t gm_sadbpc0umj5ds[129];
extern const uint8_t gm_saed870gk04of[14];
extern const uint8_t gm_saeqiapbqfqhj[28];
extern const uint8_t gm_sait90vqr6gam[33];
extern const uint8_t gm_sajhum9b4nr96[2];
extern const uint8_t gm_sajv8cd7k86pe[3];
extern const uint8_t gm_sakkgen9m77d6[16];
extern const uint8_t gm_sandsuergllg3[30];
extern const uint8_t gm_sank4l9pbf03j[19];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_sap32k6of7kh3[66];
extern const uint8_t gm_sapc82vncjfoa[29];
extern const uint8_t gm_saqgvkkehjsjb[33];
extern const uint8_t gm_sar77rocuptb5[31];
extern const uint8_t gm_sartclcojin4f[52];
extern const uint8_t gm_sasdd0129vf8p[20];
extern const uint8_t gm_sauf6ibu7mnba[5];
extern const uint8_t gm_savi5cfvaqp3a[15];
extern const uint8_t gm_savkl1knf20fd[11];
extern const uint8_t gm_savs0ep448c40[33];
extern const uint8_t gm_sb0hvot37tl00[61];
extern const uint8_t gm_sb1t57j9241lh[74];
extern const uint8_t gm_sb23l4chfnd3f[10];
extern const uint8_t gm_sb281auin9fds[20];
extern const uint8_t gm_sb7685j14iksa[41];
extern const uint8_t gm_sb7t8ia5pj1l5[19];
extern const uint8_t gm_sb8bm71lgsqi0[6];
extern const uint8_t gm_sbaogg9p69n9f[38];
extern const uint8_t gm_sbbo8a6m9u2ic[16];
extern const uint8_t gm_sbcjfjm1sdn3u[42];
extern const uint8_t gm_sbe2lidu87fed[61];
extern const uint8_t gm_sbf1f7fu8bvpt[5];
extern const uint8_t gm_sbfkk6vhbbtks[13];
extern const uint8_t gm_sbh7smhjots7v[9];
extern const uint8_t gm_sbhb8tp17a257[33];
extern const uint8_t gm_sblrthn9kdt6r[68];
extern const uint8_t gm_sbnuvhnotkfkr[5];
extern const uint8_t gm_sbol12a8gjr17[9];
extern const uint8_t gm_sbp7rkf7ng8nb[33];
extern const uint8_t gm_sbsmevjmneb3d[55];
extern const uint8_t gm_sbtpqmkmtr4s9[38];
extern const uint8_t gm_sc092629f9on4[15];
extern const uint8_t gm_sc0he2rgu6a2c[40];
extern const uint8_t gm_sc0i66qc606nr[13];
extern const uint8_t gm_sc24ftfhihd1h[4];
extern const uint8_t gm_sc30ktgbs45q0[4];
extern const uint8_t gm_sc6uqn3rvm1p8[56];
extern const uint8_t gm_sc7ivrb8t36mb[12];
extern const uint8_t gm_sc829ikr3c206[10];
extern const uint8_t gm_sc8obklajb0e7[40];
extern const uint8_t gm_sc8v94psr8v3s[21];
extern const uint8_t gm_sc92utnrdaeo1[12];
extern const uint8_t gm_sc9goq69s6n9d[37];
extern const uint8_t gm_scbq2ng311vcu[18];
extern const uint8_t gm_sce17b5bgr106[38];
extern const uint8_t gm_scffrkp2h220o[5];
extern const uint8_t gm_scj5t5gs5kk59[78];
extern const uint8_t gm_scj94qm5jal95[97];
extern const uint8_t gm_scjbu6gm2hrhf[8];
extern const uint8_t gm_sclhssivsh27a[37];
extern const uint8_t gm_scon5d5hl81e6[17];
extern const uint8_t gm_scp1b2sk2nlmr[8];
extern const uint8_t gm_scp2qpf148e0h[31];
extern const uint8_t gm_scq4j3j3c00j6[41];
extern const uint8_t gm_scq91tgm9lph4[6];
extern const uint8_t gm_scrjehcehrfpv[15];
extern const uint8_t gm_scs1evojsik8q[4];
extern const uint8_t gm_scsl23nf1o7fu[13];
extern const uint8_t gm_scu9777ipe83b[28];
extern const uint8_t gm_scvmbht29gva9[7];
extern const uint8_t gm_scvsibgrrt3sc[13];
extern const uint8_t gm_sd28nb0n7lqmc[13];
extern const uint8_t gm_sd3b7a2bnmpef[25];
extern const uint8_t gm_sd5g4r2t5gcbk[25];
extern const uint8_t gm_sd5hivdei6v3s[22];
extern const uint8_t gm_sd6t9e70pfcub[29];
extern const uint8_t gm_sd7p31mtitiq9[3];
extern const uint8_t gm_sd9ri1vmgds82[9];
extern const uint8_t gm_sda02md5lagkh[11];
extern const uint8_t gm_sdark9dtsgt1q[41];
extern const uint8_t gm_sdc36oketvdk3[4];
extern const uint8_t gm_sdf319kmi28bu[17];
extern const uint8_t gm_sdhjq72t0cbpl[9];
extern const uint8_t gm_sdjp1iiokf034[25];
extern const uint8_t gm_sdq3fc3eu3ll2[13];
extern const uint8_t gm_sdqepod4pd896[15];
extern const uint8_t gm_sdrrh4gk917l3[10];
extern const uint8_t gm_sds0tnbefk9cl[20];
extern const uint8_t gm_sdtnu56jsuhl2[8];
extern const uint8_t gm_sdugj3qbhl84q[5];
extern const uint8_t gm_sdv4asmg9feh5[12];
extern const uint8_t gm_sdvkaj73n9goh[24];
extern const uint8_t gm_se055duut4b83[32];
extern const uint8_t gm_se0kk0u6b53ko[6];
extern const uint8_t gm_se2825l04cfqv[10];
extern const uint8_t gm_se2a9lqlhae47[22];
extern const uint8_t gm_se3b4jalim8at[6];
extern const uint8_t gm_se7ecnl2agot9[12];
extern const uint8_t gm_se84lb2ddmuai[21];
extern const uint8_t gm_se8mq1e2gn8h6[12];
extern const uint8_t gm_se8us8vie9a8a[37];
extern const uint8_t gm_sear9h0hhleaj[6];
extern const uint8_t gm_secrjke11f3ph[13];
extern const uint8_t gm_sed3m6illcs0c[29];
extern const uint8_t gm_sedqspk7o41v4[3];
extern const uint8_t gm_see48nut40kq2[13];
extern const uint8_t gm_seetp00i0e1ol[8];
extern const uint8_t gm_sefdscg7keghe[11];
extern const uint8_t gm_sefk7cselekki[3];
extern const uint8_t gm_sefm2qc8vf2ld[5];
extern const uint8_t gm_sehf1ajl5jbrm[6];
extern const uint8_t gm_sej0mmp3fhvu3[20];
extern const uint8_t gm_sejhkdc432rod[11];
extern const uint8_t gm_sekb1d43i0ft2[10];
extern const uint8_t gm_sekmurq2ua2sf[6];
extern const uint8_t gm_sel5oh1k2839e[12];
extern const uint8_t gm_sel9g0p6nvj3i[63];
extern const uint8_t gm_semavgcmso3pp[33];
extern const uint8_t gm_sencmbgnvrve5[18];
extern const uint8_t gm_seplhq3i7l38b[195];
extern const uint8_t gm_sere4egksv3ac[103];
extern const uint8_t gm_sescofr8m4g3o[5];
extern const uint8_t gm_seue7mq07v0oc[6];
extern const uint8_t gm_sf0f3lvsd76jf[17];
extern const uint8_t gm_sf0p9o7g7fr6l[7];
extern const uint8_t gm_sf1f5se9222sg[35];
extern const uint8_t gm_sf22i79i4hbq1[7];
extern const uint8_t gm_sf2ds7mbb8r4c[17];
extern const uint8_t gm_sf3ii7gekd9ll[13];
extern const uint8_t gm_sf4ahu9mfer7v[5];
extern const uint8_t gm_sf6buv3gbt82t[29];
extern const uint8_t gm_sf7i1lm4fle4a[18];
extern const uint8_t gm_sf95vtk76dt5j[21];
extern const uint8_t gm_sfa00o5gkcj29[5];
extern const uint8_t gm_sfaa1tvv8ddgg[16];
extern const uint8_t gm_sfc28giak7be5[31];
extern const uint8_t gm_sfc624hllrs4g[6];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfg1v6bqcbbav[10];
extern const uint8_t gm_sfhbo1m6f9ql4[35];
extern const uint8_t gm_sfirulsohnj91[41];
extern const uint8_t gm_sfjc41f66fqb2[10];
extern const uint8_t gm_sfjuf1jo6fusr[8];
extern const uint8_t gm_sfkrpkv21b1rq[4];
extern const uint8_t gm_sflee3fpg0btv[5];
extern const uint8_t gm_sfll40jgr4opl[4];
extern const uint8_t gm_sfm6vc4bhnr4s[44];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfmm1kh41nanh[15];
extern const uint8_t gm_sfmov9pb6t5lt[14];
extern const uint8_t gm_sfne4e7hfo6ag[51];
extern const uint8_t gm_sfocmetde6c9f[26];
extern const uint8_t gm_sfpnp190uvmtl[59];
extern const uint8_t gm_sfpradjdtiuev[11];
extern const uint8_t gm_sfsgd7am8l08o[26];
extern const uint8_t gm_sfsnsm5njae7n[19];
extern const uint8_t gm_sftj29akdpqd4[29];
extern const uint8_t gm_sfu1s4a4bo4he[25];
extern const uint8_t gm_sfvlma33khle8[11];
extern const uint8_t gm_sg398rgmck67b[4];
extern const uint8_t gm_sg3dnv3iaqhkk[8];
extern const uint8_t gm_sg3tbh7ao0hd4[14];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg5khilhaakst[16];
extern const uint8_t gm_sg71mqv9mtu78[33];
extern const uint8_t gm_sg7537j7atjen[18];
extern const uint8_t gm_sg7ehu0788odv[8];
extern const uint8_t gm_sg7h8lcattjoq[13];
extern const uint8_t gm_sg7hdgsa2pmf6[106];
extern const uint8_t gm_sg9102k54psou[16];
extern const uint8_t gm_sg9fnspse4evr[22];
extern const uint8_t gm_sg9jgul5mijnd[49];
extern const uint8_t gm_sga4ts7goi67f[32];
extern const uint8_t gm_sgankvlme129s[3];
extern const uint8_t gm_sgbf02ifiteq5[31];
extern const uint8_t gm_sgbklk5omjecv[29];
extern const uint8_t gm_sgc0gatbmtea3[13];
extern const uint8_t gm_sgc342kkehoor[18];
extern const uint8_t gm_sgc7crh43q9tj[6];
extern const uint8_t gm_sgcj0gjfdljat[11];
extern const uint8_t gm_sgfqei77bsia8[4];
extern const uint8_t gm_sggmh06s4b0cs[23];
extern const uint8_t gm_sgh56n8u2lfli[138];
extern const uint8_t gm_sgjmsnv8ccaed[49];
extern const uint8_t gm_sgksioc7kn741[22];
extern const uint8_t gm_sgmhjobbma3ob[43];
extern const uint8_t gm_sgnt3t4lgofos[35];
extern const uint8_t gm_sgp5gt1voa0tq[12];
extern const uint8_t gm_sgvln0vb20p94[17];
extern const uint8_t gm_sh0h8t5us2qkm[15];
extern const uint8_t gm_sh3p0d7e3dc4p[5];
extern const uint8_t gm_sh4niqnmh73co[6];
extern const uint8_t gm_sh4ufq9bak51r[13];
extern const uint8_t gm_sh54qlvpeqnin[10];
extern const uint8_t gm_sh9oa60h76k1u[8];
extern const uint8_t gm_sh9sks72142ms[17];
extern const uint8_t gm_shb5mqv6etf1t[5];
extern const uint8_t gm_shb915r3l65ul[3];
extern const uint8_t gm_shde4bsckk9mt[4];
extern const uint8_t gm_shem79vgdue54[5];
extern const uint8_t gm_shg24ogv0rnt4[14];
extern const uint8_t gm_shge5n743ua4h[3];
extern const uint8_t gm_shm5oj4temhh6[33];
extern const uint8_t gm_shmdne5cle16i[8];
extern const uint8_t gm_shpjv534b7s2h[159];
extern const uint8_t gm_shqn2dgvujf5o[13];
extern const uint8_t gm_shuj8drmk4t93[9];
extern const uint8_t gm_shv2qb39iqelf[31];
extern const uint8_t gm_shv6kkd8qg13e[38];
extern const uint8_t gm_shvoch74oh0kq[59];
extern const uint8_t gm_shvp36midgf58[10];
extern const uint8_t gm_si1kalsj77bue[41];
extern const uint8_t gm_si3gl13ja6i29[7];
extern const uint8_t gm_si5ddoul1aupc[46];
extern const uint8_t gm_si731m8b0sr6s[4];
extern const uint8_t gm_si85rrmr85cok[12];
extern const uint8_t gm_siamquc19uikr[2];
extern const uint8_t gm_sicfped8s368m[58];
extern const uint8_t gm_sicq1bvp13t5d[23];
extern const uint8_t gm_sideqrlbldrh7[26];
extern const uint8_t gm_sie1pq1m4mo8b[29];
extern const uint8_t gm_sif1vrg863mo2[93];
extern const uint8_t gm_sifqpftcv49j6[22];
extern const uint8_t gm_sigup1gvr7a13[5];
extern const uint8_t gm_sij7ll6bpfr98[15];
extern const uint8_t gm_sijvlope91krv[31];
extern const uint8_t gm_siklni1kauva6[6];
extern const uint8_t gm_sil55316v69r8[23];
extern const uint8_t gm_simqpapdqf8iv[40];
extern const uint8_t gm_sing8pfld8brt[3];
extern const uint8_t gm_sinoph5a0op58[10];
extern const uint8_t gm_siscc5ella8ma[4];
extern const uint8_t gm_sisjr6ep7j5j0[79];
extern const uint8_t gm_situapcg7atp6[3];
extern const uint8_t gm_siv0q8us9f9sh[13];
extern const uint8_t gm_siv1vjr1gaenb[13];
extern const uint8_t gm_sj0tu4mea4egk[5];
extern const uint8_t gm_sj2pdhqdnnh86[3];
extern const uint8_t gm_sj4o6222mnbmq[16];
extern const uint8_t gm_sj5itstenu9mg[12];
extern const uint8_t gm_sj815koajgkmb[6];
extern const uint8_t gm_sj8ptihcm0srb[51];
extern const uint8_t gm_sj9krj49k3580[10];
extern const uint8_t gm_sjb60mo5hejk2[6];
extern const uint8_t gm_sjcdr1cibbeq6[64];
extern const uint8_t gm_sjchflvcl3bfj[9];
extern const uint8_t gm_sjcm18p35o9rq[4];
extern const uint8_t gm_sjdmecn43mg7g[5];
extern const uint8_t gm_sjds8o3l7mmnl[5];
extern const uint8_t gm_sjg90l7q4kg8o[56];
extern const uint8_t gm_sjguhtmsnuhlj[58];
extern const uint8_t gm_sjk9nricijji8[45];
extern const uint8_t gm_sjkg27kmogh66[7];
extern const uint8_t gm_sjl6g0cioc503[9];
extern const uint8_t gm_sjn4krvshoajd[26];
extern const uint8_t gm_sjnkguo0atpm5[3];
extern const uint8_t gm_sjnl36ocas0o1[11];
extern const uint8_t gm_sjns4htl73pl8[16];
extern const uint8_t gm_sjojf6rrbl49u[6];
extern const uint8_t gm_sjqp7nokhg4lk[5];
extern const uint8_t gm_sjrfhni982v07[32];
extern const uint8_t gm_sjrimf03ml0ct[13];
extern const uint8_t gm_sk0g3po7mv29v[12];
extern const uint8_t gm_sk0h761p8pjoe[43];
extern const uint8_t gm_sk2dpusgkm375[22];
extern const uint8_t gm_sk2jetusccfle[14];
extern const uint8_t gm_sk3qij0lrr43j[7];
extern const uint8_t gm_sk4bpl5a3cqoi[23];
extern const uint8_t gm_sk4tdtvin0g62[31];
extern const uint8_t gm_sk6k62bfi6ka6[19];
extern const uint8_t gm_sk6svdt0s2mvm[7];
extern const uint8_t gm_sk71kk4665fg9[34];
extern const uint8_t gm_sk754mj3p1el6[2];
extern const uint8_t gm_sk7ckkvc4fg11[28];
extern const uint8_t gm_sk9qhfibomcn3[48];
extern const uint8_t gm_skdalh0o0hret[59];
extern const uint8_t gm_skfks8nrdfdgv[5];
extern const uint8_t gm_skg16mqffvnq6[4];
extern const uint8_t gm_skictdhaf7k5v[6];
extern const uint8_t gm_skijrg68314qg[9];
extern const uint8_t gm_skitlfth41vkq[7];
extern const uint8_t gm_skl3b78lo1gln[5];
extern const uint8_t gm_skl3cimaihkgu[26];
extern const uint8_t gm_skmr2rgcse4gr[14];
extern const uint8_t gm_sknjgunq9356n[30];
extern const uint8_t gm_skqa2fjpbsodp[9];
extern const uint8_t gm_skqb5p67mhjp2[43];
extern const uint8_t gm_sktovpoobab1h[23];
extern const uint8_t gm_sktpp3fjerrpt[32];
extern const uint8_t gm_skucss3rkslf9[57];
extern const uint8_t gm_skue5huof65fj[80];
extern const uint8_t gm_sl39pktlmgtl2[19];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl66hhhp1j2a6[14];
extern const uint8_t gm_sl7562rl6kuvh[7];
extern const uint8_t gm_sl935l3jslu0o[28];
extern const uint8_t gm_sl9i9hcgkt8fd[97];
extern const uint8_t gm_sl9mgk5ho4kmr[29];
extern const uint8_t gm_sl9nvct67or45[3];
extern const uint8_t gm_sl9pujidpnv0r[4];
extern const uint8_t gm_sla1l2pt1mfvt[3];
extern const uint8_t gm_slbfl8l7n523s[7];
extern const uint8_t gm_slbn3chj3p1e1[49];
extern const uint8_t gm_slbnluika7poc[11];
extern const uint8_t gm_sldko3n5g3766[58];
extern const uint8_t gm_sle8ns3533bst[16];
extern const uint8_t gm_slfcjb9tfk917[27];
extern const uint8_t gm_slfpvqm0f02j6[8];
extern const uint8_t gm_slg1gdqpr4sdg[49];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_slh6d6uosdbkg[35];
extern const uint8_t gm_sljdair45oqft[31];
extern const uint8_t gm_slku641rnhls8[7];
extern const uint8_t gm_slltll6ecd8rl[39];
extern const uint8_t gm_slnbdrs18rons[6];
extern const uint8_t gm_slni8vfv3lequ[22];
extern const uint8_t gm_slnkfiltk5b43[57];
extern const uint8_t gm_slq0l63qf1dvs[11];
extern const uint8_t gm_slqtt99r493q9[102];
extern const uint8_t gm_slsmq9u0kk3l3[6];
extern const uint8_t gm_slu3lsfv09uua[25];
extern const uint8_t gm_sm139pecc5n3p[6];
extern const uint8_t gm_sm1iup9eb4u28[13];
extern const uint8_t gm_sm30gjvs8dlav[7];
extern const uint8_t gm_sm399snoi2v85[3];
extern const uint8_t gm_sm7qdm4gk14td[7];
extern const uint8_t gm_sm7s66sg1itc1[4];
extern const uint8_t gm_sm9otrmuq5hp3[34];
extern const uint8_t gm_smatmsv0oedot[8];
extern const uint8_t gm_smbmfla2idsdo[68];
extern const uint8_t gm_smjg62rnkmnon[21];
extern const uint8_t gm_smkeks49vtheo[31];
extern const uint8_t gm_smlifs2umbvsq[8];
extern const uint8_t gm_smmd21sate669[46];
extern const uint8_t gm_smmus0krp2svr[6];
extern const uint8_t gm_smo0ade7fakou[8];
extern const uint8_t gm_smokc2bumuuvb[124];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smovt8m5cpa13[7];
extern const uint8_t gm_smq782v21t8v5[9];
extern const uint8_t gm_smr1r7ugehv5r[19];
extern const uint8_t gm_smtmd013g2edr[4];
extern const uint8_t gm_smu1qqop2463k[53];
extern const uint8_t gm_smu4n91ve4e0v[4];
extern const uint8_t gm_smu7pgtq1jgcb[54];
extern const uint8_t gm_smuct353cc4hq[5];
extern const uint8_t gm_smv20k805bk9c[15];
extern const uint8_t gm_sn0d6pm4psq1h[21];
extern const uint8_t gm_sn2nv9doqtqt3[5];
extern const uint8_t gm_sn47urokcort4[18];
extern const uint8_t gm_sn57mt8igjdaa[5];
extern const uint8_t gm_sn68oj251cu21[38];
extern const uint8_t gm_sn8c4o9a7lthb[28];
extern const uint8_t gm_sn8d077r4fgpq[26];
extern const uint8_t gm_snd69jrnj9kdn[42];
extern const uint8_t gm_snemlnnsbdb13[46];
extern const uint8_t gm_snenkhfev166s[3];
extern const uint8_t gm_snfsrvfr6vnkt[8];
extern const uint8_t gm_snh0sl2cdagdn[13];
extern const uint8_t gm_sni9iu6vnvsjk[44];
extern const uint8_t gm_snk3kkdsb32a9[129];
extern const uint8_t gm_snlqf7m58jjdu[5];
extern const uint8_t gm_snm77g00so1si[12];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_snrcl8rjg4487[8];
extern const uint8_t gm_snrp4gafesl8r[26];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_snt0968qgofbj[37];
extern const uint8_t gm_snukl6jqep6jf[4];
extern const uint8_t gm_snvn4jaklkik3[65];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so7svtiv1a8q1[5];
extern const uint8_t gm_so8cik47e3h2s[19];
extern const uint8_t gm_so9fi6r28770a[3];
extern const uint8_t gm_so9iri5sgtvgk[8];
extern const uint8_t gm_soaev64pou0k6[54];
extern const uint8_t gm_sob5t135sl7q9[34];
extern const uint8_t gm_sobma8mhfoeul[6];
extern const uint8_t gm_soc64bhm712u9[65];
extern const uint8_t gm_soeo46rfuspd5[32];
extern const uint8_t gm_sofbtko7t8taa[5];
extern const uint8_t gm_sog9gpimub31i[7];
extern const uint8_t gm_soh97sflbds87[11];
extern const uint8_t gm_soimgd0jo62fr[28];
extern const uint8_t gm_sojaiddkilno8[7];
extern const uint8_t gm_sokpg5qd8r9va[20];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_sonhdjr4nc418[10];
extern const uint8_t gm_soq0ecbboa994[21];
extern const uint8_t gm_sosa5l0k6d34c[15];
extern const uint8_t gm_sou1qqe3k350t[13];
extern const uint8_t gm_southrlg4k72m[6];
extern const uint8_t gm_sp02l2e4viomq[26];
extern const uint8_t gm_sp02qqgucmpt7[3];
extern const uint8_t gm_sp0bci8i8o3nt[3];
extern const uint8_t gm_sp0l171g2m7ho[25];
extern const uint8_t gm_sp1784q48t8s2[4];
extern const uint8_t gm_sp4518j1p6r9m[19];
extern const uint8_t gm_sp6bf9nji9g1j[9];
extern const uint8_t gm_sp7619gun38fi[63];
extern const uint8_t gm_sp7cdd0n91vli[8];
extern const uint8_t gm_spb7dvkqr71v2[77];
extern const uint8_t gm_spg721466o4nu[108];
extern const uint8_t gm_spghmfn4rjv14[22];
extern const uint8_t gm_sph2ok2gisvb9[28];
extern const uint8_t gm_spiov306ab2eh[10];
extern const uint8_t gm_spjfgtrrvac57[14];
extern const uint8_t gm_spki3o9t7n682[4];
extern const uint8_t gm_splof8f7gra11[8];
extern const uint8_t gm_spnad0ot4gagr[10];
extern const uint8_t gm_spncc9hduhmp8[33];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_spr58rf5jem6i[58];
extern const uint8_t gm_sps7gfr3iknaa[5];
extern const uint8_t gm_spuk9sqnoo3ai[13];
extern const uint8_t gm_spvqf4hejjdbj[7];
extern const uint8_t gm_sq0p2ifj52tjf[8];
extern const uint8_t gm_sq0vrp87uto2u[12];
extern const uint8_t gm_sq2ta0ln2qvqo[47];
extern const uint8_t gm_sq43o0crfp05h[18];
extern const uint8_t gm_sq53ajg2dhrbb[49];
extern const uint8_t gm_sq5asa9kp831r[17];
extern const uint8_t gm_sq8b2uior35pk[12];
extern const uint8_t gm_sq8e4jok48g31[48];
extern const uint8_t gm_sq98g0itpb0cn[19];
extern const uint8_t gm_sq9lne9r5j3u2[8];
extern const uint8_t gm_sqbeg0292ok95[7];
extern const uint8_t gm_sqebno1t889gt[33];
extern const uint8_t gm_sqg9do4ma3giu[6];
extern const uint8_t gm_sqi7tb51umq69[13];
extern const uint8_t gm_sqkn3op33hp4i[24];
extern const uint8_t gm_sqmomekcvthk1[80];
extern const uint8_t gm_sqof8dgnasnqk[69];
extern const uint8_t gm_sqp133sovb148[25];
extern const uint8_t gm_sqqb2v8n1lnoe[5];
extern const uint8_t gm_sqqtsglgb4lu3[28];
extern const uint8_t gm_sqr1rjjq3dpuh[17];
extern const uint8_t gm_sqt833mkm755s[12];
extern const uint8_t gm_sqtdrs7a8a9fj[5];
extern const uint8_t gm_sqtomu4j7hl3d[6];
extern const uint8_t gm_squ28hiip8ira[13];
extern const uint8_t gm_squ8omnbkkisu[9];
extern const uint8_t gm_sqvepl1893o5g[3];
extern const uint8_t gm_sr12ukrgmispo[10];
extern const uint8_t gm_sr1fqieole5kr[9];
extern const uint8_t gm_sr1l176jjo6jp[5];
extern const uint8_t gm_sr23o038u76nd[13];
extern const uint8_t gm_sr462lclo52fq[8];
extern const uint8_t gm_sr4magk9naq4q[23];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr4vl7ov3g7t6[55];
extern const uint8_t gm_sr5hmn4fnbh3s[3];
extern const uint8_t gm_sr6i6ans386ga[45];
extern const uint8_t gm_sr7sfbbsona7q[10];
extern const uint8_t gm_sr8plc781smp0[8];
extern const uint8_t gm_srar03v1ldkqi[49];
extern const char gm_src4nj79mj9jk57[];
extern const char gm_src7hmnlrtmirgt[];
extern const char gm_src8m8lg034q48k[];
extern const char gm_srcam3eta7u4mec[];
extern const char gm_srcbq9k9kvdokbf[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srccujoh2vgr9aq[];
extern const char gm_srce5lfiiur8udn[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcfpg6jsb3cfp6[];
extern const char gm_srch12rfrebvus5[];
extern const char gm_srchb3q445ql7i6[];
extern const char gm_srcintcpduj3u2g[];
extern const char gm_srcip69en21ht7v[];
extern const char gm_srcn623bb2dv5no[];
extern const char gm_srcngug8co99ok1[];
extern const char gm_srcoa5tg48qb85s[];
extern const char gm_srcochlrb3nk64u[];
extern const char gm_srcp0l171g2m7ho[];
extern const char gm_srcslgepk183b7r[];
extern const uint8_t gm_sreop6h89ulb0[18];
extern const uint8_t gm_srg30626j66d1[140];
extern const uint8_t gm_srgao1ir81l50[14];
extern const uint8_t gm_srhn9tdfkutrk[7];
extern const uint8_t gm_srji1enk20v8f[21];
extern const uint8_t gm_srkbv7g2spehb[33];
extern const uint8_t gm_srnn7fn5ngpbk[17];
extern const uint8_t gm_srqmunh3ba86d[20];
extern const uint8_t gm_srrspu7tkeoug[68];
extern const uint8_t gm_sru4dh297ccek[19];
extern const uint8_t gm_srua7hn34dkbr[8];
extern const uint8_t gm_srucsf9466hv7[5];
extern const uint8_t gm_srv4dcfccuset[3];
extern const uint8_t gm_srv7efdnr211j[12];
extern const uint8_t gm_srvc4tdn4aqfv[7];
extern const uint8_t gm_srvl2rg1hpk9a[16];
extern const uint8_t gm_ss27lm4pmhcij[45];
extern const uint8_t gm_ss34ilcmun9p0[19];
extern const uint8_t gm_ss6g2koqn63bf[5];
extern const uint8_t gm_ss6hmjpokkg23[13];
extern const uint8_t gm_ss9d51lhe1orq[46];
extern const uint8_t gm_ssbb728kngg91[79];
extern const uint8_t gm_sscekt5vbls0f[18];
extern const uint8_t gm_sscvos19u8jd8[24];
extern const uint8_t gm_sscvrrn5ee92a[97];
extern const uint8_t gm_ssdho4pv9rajn[55];
extern const uint8_t gm_sse4og0vn1mc5[33];
extern const uint8_t gm_ssevkle1ss77c[13];
extern const uint8_t gm_ssfhrckkphjsd[6];
extern const uint8_t gm_sskc9227875lf[9];
extern const uint8_t gm_sskf3okq81n04[11];
extern const uint8_t gm_sskmdsnq9bigv[10];
extern const uint8_t gm_ssld67umkdenq[20];
extern const uint8_t gm_sso4tmqr8gin2[20];
extern const uint8_t gm_sso6pgmtg5r11[3];
extern const uint8_t gm_ssoql90i47eij[46];
extern const uint8_t gm_ssq6je69stptv[114];
extern const uint8_t gm_ssqbjasrp4m5m[22];
extern const uint8_t gm_ssqd2isjrp8nh[11];
extern const uint8_t gm_ssqifgr2icd6s[3];
extern const uint8_t gm_ssqmni9f9s44u[34];
extern const uint8_t gm_ssrccrjt0tehb[39];
extern const uint8_t gm_sssjusbjeb8fr[7];
extern const uint8_t gm_sstmd1b5da98l[25];
extern const uint8_t gm_ssud7c614kqjt[5];
extern const uint8_t gm_ssulg3jrm3q2v[16];
extern const uint8_t gm_st52k2850n5r5[5];
extern const uint8_t gm_st6dd0k5nckh3[58];
extern const uint8_t gm_st7a1scb61101[16];
extern const uint8_t gm_st7fm661apctp[17];
extern const uint8_t gm_st85s3r88gecq[14];
extern const uint8_t gm_st8i5uhn201op[37];
extern const uint8_t gm_st8vis9r8b4d9[31];
extern const uint8_t gm_stb42390ups9k[6];
extern const uint8_t gm_stgqtu1f7bco8[8];
extern const uint8_t gm_stk9qd6rl9jdj[21];
extern const uint8_t gm_stkc6efbvodm1[14];
extern const uint8_t gm_stlra8b089nel[53];
extern const uint8_t gm_stmsadvf54k73[3];
extern const uint8_t gm_stnv0suiruu5q[11];
extern const uint8_t gm_stooh1vej0ram[16];
extern const uint8_t gm_stp7jrebm0auf[8];
extern const uint8_t gm_stqsuuvp1i0pf[23];
extern const uint8_t gm_str26682vod5l[38];
extern const uint8_t gm_str5hsguai1r7[34];
extern const uint8_t gm_strca8t49bpqu[2];
extern const uint8_t gm_sts5j6f5pkov0[5];
extern const uint8_t gm_stshdb5m6rl63[5];
extern const uint8_t gm_stt50isac07pf[46];
extern const uint8_t gm_stuutd7nfq21h[3];
extern const uint8_t gm_stv59gn45ivj9[37];
extern const uint8_t gm_stv6f87bn9v0e[7];
extern const uint8_t gm_su0h0fbu8l4ri[30];
extern const uint8_t gm_su28d8kir9fan[10];
extern const uint8_t gm_su43dt5mihp55[22];
extern const uint8_t gm_su58q188fvc2a[12];
extern const uint8_t gm_su5aphvk91ma7[44];
extern const uint8_t gm_su5bsj1nioctr[22];
extern const uint8_t gm_su5dv07glhc06[37];
extern const uint8_t gm_su5tga7voctrl[7];
extern const uint8_t gm_su625mqe35g86[49];
extern const uint8_t gm_su857f8o8i6a0[13];
extern const uint8_t gm_sueo2nge7h013[14];
extern const uint8_t gm_suh21tg0nqmfn[10];
extern const uint8_t gm_sujli4dml3ipq[8];
extern const uint8_t gm_sulvvqvd5gcql[15];
extern const uint8_t gm_suu5j5c20v4ok[15];
extern const uint8_t gm_suvfev0p3no04[9];
extern const uint8_t gm_suvioac7tr94t[10];
extern const uint8_t gm_sv0285a7k6k1l[13];
extern const uint8_t gm_sv44h36stbh8s[7];
extern const uint8_t gm_sv44jtv8t2k3l[81];
extern const uint8_t gm_sv4jvo5eoeo8t[7];
extern const uint8_t gm_sv780b5h8ctvg[28];
extern const uint8_t gm_svd1idu6ksvnb[90];
extern const uint8_t gm_svdl0vjc2ha7u[50];
extern const uint8_t gm_svdsal9bavsj8[21];
extern const uint8_t gm_svfcida1o1pq3[7];
extern const uint8_t gm_svfn64lgobnrm[48];
extern const uint8_t gm_svgiumrfk8vkf[73];
extern const uint8_t gm_svgk3n4sk1uat[9];
extern const uint8_t gm_svhs0h289qk4r[27];
extern const uint8_t gm_svivu54u4uhtg[8];
extern const uint8_t gm_svj2mudio0eed[18];
extern const uint8_t gm_svjffj72141sf[6];
extern const uint8_t gm_svjl1hr0jvvbv[9];
extern const uint8_t gm_svlbiokurll04[12];
extern const uint8_t gm_svnpflkpvd513[5];
extern const uint8_t gm_svpdinmqvv7hk[12];
extern const uint8_t gm_svq539fg740gg[7];
extern const uint8_t gm_svrv9jmovu8v4[20];
extern const uint8_t gm_svs91tvrok38m[7];
extern const uint8_t gm_svsbh0404ivr6[6];
extern const uint8_t gm_svsm5u96riots[18];
extern const uint8_t gm_svth7kg659g2i[13];
extern const uint8_t gm_svtktff6b3snn[3];
extern const uint8_t gm_svurqcoqldl32[83];
extern const gm_tmpl gm_tpl00b67aeoiuop;
extern const uint32_t gm_tpl00b67aeoiuop_i[];
extern const gm_tmpl_piece gm_tpl00b67aeoiuop_p[];
extern const gm_spec *const gm_tpl00b67aeoiuop_s[];
extern const gm_tmpl_piece gm_tpl00eps1l57c5a_p[];
extern const gm_tmpl gm_tpl00nmcu166crh;
extern const uint32_t gm_tpl00nmcu166crh_i[];
extern const gm_tmpl_piece gm_tpl00nmcu166crh_p[];
extern const gm_spec *const gm_tpl00nmcu166crh_s[];
extern const gm_spec *const gm_tpl01fkj9ukhaa3_s[];
extern const uint32_t gm_tpl01td1tko3qio_i[];
extern const gm_tmpl gm_tpl07mnbdjjl9l9;
extern const uint32_t gm_tpl07mnbdjjl9l9_i[];
extern const gm_tmpl_piece gm_tpl07mnbdjjl9l9_p[];
extern const gm_spec *const gm_tpl07mnbdjjl9l9_s[];
extern const gm_tmpl_piece gm_tpl0djpliea0o38_p[];
extern const uint32_t gm_tpl0ej2jrvho6u0_i[];
extern const gm_tmpl_piece gm_tpl0eumfheo3vtt_p[];
extern const gm_tmpl gm_tpl0f11vet24cfp;
extern const uint32_t gm_tpl0f11vet24cfp_i[];
extern const gm_tmpl_piece gm_tpl0f11vet24cfp_p[];
extern const gm_spec *const gm_tpl0f11vet24cfp_s[];
extern const gm_spec *const gm_tpl0fdke0kkivcj_s[];
extern const gm_tmpl_piece gm_tpl0fpifsdum8e8_p[];
extern const gm_tmpl gm_tpl0nkr24e0pbov;
extern const uint32_t gm_tpl0nkr24e0pbov_i[];
extern const gm_tmpl_piece gm_tpl0nkr24e0pbov_p[];
extern const gm_spec *const gm_tpl0nkr24e0pbov_s[];
extern const uint32_t gm_tpl0o2pvt74r1jo_i[];
extern const gm_tmpl_piece gm_tpl0o80ilivc5vg_p[];
extern const uint32_t gm_tpl0ouup31b2m3a_i[];
extern const gm_tmpl gm_tpl0qht8d5me9ih;
extern const uint32_t gm_tpl0qht8d5me9ih_i[];
extern const gm_tmpl_piece gm_tpl0qht8d5me9ih_p[];
extern const gm_spec *const gm_tpl0qht8d5me9ih_s[];
extern const gm_tmpl gm_tpl0qtvff8tbmrk;
extern const uint32_t gm_tpl0qtvff8tbmrk_i[];
extern const gm_tmpl_piece gm_tpl0qtvff8tbmrk_p[];
extern const gm_spec *const gm_tpl0qtvff8tbmrk_s[];
extern const uint32_t gm_tpl0tr163o4bba1_i[];
extern const uint32_t gm_tpl0v0dinrpdv6d_i[];
extern const gm_spec *const gm_tpl0v0dinrpdv6d_s[];
extern const gm_spec *const gm_tpl10tenob4hk5k_s[];
extern const gm_spec *const gm_tpl11g5872m2bht_s[];
extern const gm_tmpl gm_tpl16elqfq3d1nr;
extern const uint32_t gm_tpl16elqfq3d1nr_i[];
extern const gm_tmpl_piece gm_tpl16elqfq3d1nr_p[];
extern const gm_spec *const gm_tpl16elqfq3d1nr_s[];
extern const gm_tmpl_piece gm_tpl1dirc8ldrsao_p[];
extern const gm_tmpl gm_tpl1kmako3cfauf;
extern const uint32_t gm_tpl1kmako3cfauf_i[];
extern const gm_tmpl_piece gm_tpl1kmako3cfauf_p[];
extern const gm_spec *const gm_tpl1kmako3cfauf_s[];
extern const gm_tmpl gm_tpl1lvejpvpq0qh;
extern const uint32_t gm_tpl1lvejpvpq0qh_i[];
extern const gm_tmpl_piece gm_tpl1lvejpvpq0qh_p[];
extern const gm_spec *const gm_tpl1lvejpvpq0qh_s[];
extern const gm_tmpl gm_tpl1m8i6hjdkujp;
extern const uint32_t gm_tpl1m8i6hjdkujp_i[];
extern const gm_tmpl_piece gm_tpl1m8i6hjdkujp_p[];
extern const gm_spec *const gm_tpl1m8i6hjdkujp_s[];
extern const gm_tmpl gm_tpl1okik3clcoee;
extern const uint32_t gm_tpl1okik3clcoee_i[];
extern const gm_tmpl_piece gm_tpl1okik3clcoee_p[];
extern const gm_spec *const gm_tpl1okik3clcoee_s[];
extern const gm_tmpl_piece gm_tpl1qq6rf1tb5ds_p[];
extern const gm_tmpl gm_tpl1rdf0mm7rjgv;
extern const uint32_t gm_tpl1rdf0mm7rjgv_i[];
extern const gm_tmpl_piece gm_tpl1rdf0mm7rjgv_p[];
extern const gm_spec *const gm_tpl1rdf0mm7rjgv_s[];
extern const uint32_t gm_tpl1rfj3tqlepqo_i[];
extern const gm_spec *const gm_tpl1rl5q0rqbd7p_s[];
extern const gm_tmpl_piece gm_tpl1trglbf33oss_p[];
extern const uint32_t gm_tpl20t94jlvdndv_i[];
extern const gm_spec *const gm_tpl21lvst2ss96k_s[];
extern const gm_spec *const gm_tpl23mh8eh9cef6_s[];
extern const gm_spec *const gm_tpl24akea6083ka_s[];
extern const gm_tmpl_piece gm_tpl2btkd0vtln0o_p[];
extern const gm_tmpl gm_tpl2dia2gbnfh9l;
extern const uint32_t gm_tpl2dia2gbnfh9l_i[];
extern const gm_tmpl_piece gm_tpl2dia2gbnfh9l_p[];
extern const gm_spec *const gm_tpl2dia2gbnfh9l_s[];
extern const gm_tmpl gm_tpl2egb012obd94;
extern const uint32_t gm_tpl2egb012obd94_i[];
extern const gm_tmpl_piece gm_tpl2egb012obd94_p[];
extern const gm_spec *const gm_tpl2egb012obd94_s[];
extern const uint32_t gm_tpl2f9qqcjkh29p_i[];
extern const gm_tmpl gm_tpl2fb8qlpeqlet;
extern const uint32_t gm_tpl2fb8qlpeqlet_i[];
extern const gm_tmpl_piece gm_tpl2fb8qlpeqlet_p[];
extern const gm_spec *const gm_tpl2fb8qlpeqlet_s[];
extern const gm_tmpl gm_tpl2g2o9ile1980;
extern const uint32_t gm_tpl2g2o9ile1980_i[];
extern const gm_tmpl_piece gm_tpl2g2o9ile1980_p[];
extern const gm_spec *const gm_tpl2g2o9ile1980_s[];
extern const gm_tmpl_piece gm_tpl2kgmgv2ueqo4_p[];
extern const gm_tmpl_piece gm_tpl2mc2g7rvq97h_p[];
extern const gm_tmpl gm_tpl2qal2i0dmdum;
extern const uint32_t gm_tpl2qal2i0dmdum_i[];
extern const gm_tmpl_piece gm_tpl2qal2i0dmdum_p[];
extern const gm_spec *const gm_tpl2qal2i0dmdum_s[];
extern const gm_tmpl gm_tpl2s7fpgand9gc;
extern const uint32_t gm_tpl2s7fpgand9gc_i[];
extern const gm_tmpl_piece gm_tpl2s7fpgand9gc_p[];
extern const gm_spec *const gm_tpl2s7fpgand9gc_s[];
extern const gm_tmpl gm_tpl3072uo9s1dtn;
extern const uint32_t gm_tpl3072uo9s1dtn_i[];
extern const gm_tmpl_piece gm_tpl3072uo9s1dtn_p[];
extern const gm_spec *const gm_tpl3072uo9s1dtn_s[];
extern const gm_tmpl gm_tpl30bsqpfobjg8;
extern const uint32_t gm_tpl30bsqpfobjg8_i[];
extern const gm_tmpl_piece gm_tpl30bsqpfobjg8_p[];
extern const gm_spec *const gm_tpl30bsqpfobjg8_s[];
extern const gm_tmpl gm_tpl31lgghh3mal3;
extern const uint32_t gm_tpl31lgghh3mal3_i[];
extern const gm_tmpl_piece gm_tpl31lgghh3mal3_p[];
extern const gm_spec *const gm_tpl31lgghh3mal3_s[];
extern const gm_tmpl gm_tpl335dut97l9dl;
extern const uint32_t gm_tpl335dut97l9dl_i[];
extern const gm_tmpl_piece gm_tpl335dut97l9dl_p[];
extern const gm_spec *const gm_tpl335dut97l9dl_s[];
extern const gm_tmpl_piece gm_tpl33jf6q62dk07_p[];
extern const uint32_t gm_tpl344kemfor61g_i[];
extern const gm_tmpl gm_tpl37uc86rluksa;
extern const uint32_t gm_tpl37uc86rluksa_i[];
extern const gm_tmpl_piece gm_tpl37uc86rluksa_p[];
extern const gm_spec *const gm_tpl37uc86rluksa_s[];
extern const gm_tmpl_piece gm_tpl3bdcsso3qmi0_p[];
extern const uint32_t gm_tpl3fu53qt58qjh_i[];
extern const gm_tmpl gm_tpl3kt8q9c3ih5v;
extern const uint32_t gm_tpl3kt8q9c3ih5v_i[];
extern const gm_tmpl_piece gm_tpl3kt8q9c3ih5v_p[];
extern const gm_spec *const gm_tpl3kt8q9c3ih5v_s[];
extern const gm_spec *const gm_tpl3l3u367o9nte_s[];
extern const gm_spec *const gm_tpl3mqfas2fo4ue_s[];
extern const gm_tmpl gm_tpl3svm07kenben;
extern const uint32_t gm_tpl3svm07kenben_i[];
extern const gm_tmpl_piece gm_tpl3svm07kenben_p[];
extern const gm_spec *const gm_tpl3svm07kenben_s[];
extern const gm_tmpl gm_tpl3tcah2c39gjk;
extern const uint32_t gm_tpl3tcah2c39gjk_i[];
extern const gm_tmpl_piece gm_tpl3tcah2c39gjk_p[];
extern const gm_spec *const gm_tpl3tcah2c39gjk_s[];
extern const gm_tmpl gm_tpl48fg75b976dc;
extern const uint32_t gm_tpl48fg75b976dc_i[];
extern const gm_tmpl_piece gm_tpl48fg75b976dc_p[];
extern const gm_spec *const gm_tpl48fg75b976dc_s[];
extern const gm_tmpl_piece gm_tpl48h8br68c917_p[];
extern const gm_tmpl gm_tpl4bpbmadpmu1i;
extern const uint32_t gm_tpl4bpbmadpmu1i_i[];
extern const gm_tmpl_piece gm_tpl4bpbmadpmu1i_p[];
extern const gm_spec *const gm_tpl4bpbmadpmu1i_s[];
extern const uint32_t gm_tpl4cbbis3gd1k3_i[];
extern const uint32_t gm_tpl4da5g6o10ghc_i[];
extern const uint32_t gm_tpl4dq73nmettt5_i[];
extern const gm_tmpl_piece gm_tpl4gs3p00joms4_p[];
extern const gm_spec *const gm_tpl4id1qqro5ieq_s[];
extern const gm_spec *const gm_tpl4mhnbmvg0r80_s[];
extern const uint32_t gm_tpl4mruu7fp92bn_i[];
extern const gm_spec *const gm_tpl4mruu7fp92bn_s[];
extern const gm_spec *const gm_tpl4s6jv60d1ova_s[];
extern const gm_tmpl gm_tpl4sdckuvlf4dl;
extern const uint32_t gm_tpl4sdckuvlf4dl_i[];
extern const gm_tmpl_piece gm_tpl4sdckuvlf4dl_p[];
extern const gm_spec *const gm_tpl4sdckuvlf4dl_s[];
extern const gm_spec *const gm_tpl4vjhulqo9e1j_s[];
extern const gm_tmpl_piece gm_tpl54tnh29jjfju_p[];
extern const gm_tmpl gm_tpl56mvlv70ecs8;
extern const uint32_t gm_tpl56mvlv70ecs8_i[];
extern const gm_tmpl_piece gm_tpl56mvlv70ecs8_p[];
extern const gm_spec *const gm_tpl56mvlv70ecs8_s[];
extern const gm_tmpl_piece gm_tpl578lpoev0s9s_p[];
extern const uint32_t gm_tpl58k6ai39p40h_i[];
extern const gm_tmpl_piece gm_tpl59iq1fkasntv_p[];
extern const gm_tmpl_piece gm_tpl59s4m8f706c9_p[];
extern const uint32_t gm_tpl5b7905cihaqk_i[];
extern const gm_tmpl gm_tpl5d3ksa1ntdkn;
extern const uint32_t gm_tpl5d3ksa1ntdkn_i[];
extern const gm_tmpl_piece gm_tpl5d3ksa1ntdkn_p[];
extern const gm_spec *const gm_tpl5d3ksa1ntdkn_s[];
extern const gm_tmpl_piece gm_tpl5g0hj2vn6uah_p[];
extern const gm_tmpl_piece gm_tpl5h4mc65ti3jt_p[];
extern const gm_tmpl_piece gm_tpl5hoqa36vdivk_p[];
extern const gm_tmpl gm_tpl5qkek6smv4rg;
extern const uint32_t gm_tpl5qkek6smv4rg_i[];
extern const gm_tmpl_piece gm_tpl5qkek6smv4rg_p[];
extern const gm_spec *const gm_tpl5qkek6smv4rg_s[];
extern const gm_spec *const gm_tpl60i3afd6fgrq_s[];
extern const gm_tmpl_piece gm_tpl6186pbdul6ge_p[];
extern const gm_tmpl_piece gm_tpl61lhai9t1j0r_p[];
extern const gm_tmpl gm_tpl63djfct0mcad;
extern const uint32_t gm_tpl63djfct0mcad_i[];
extern const gm_tmpl_piece gm_tpl63djfct0mcad_p[];
extern const gm_spec *const gm_tpl63djfct0mcad_s[];
extern const gm_tmpl gm_tpl69qlgb4nvkqp;
extern const uint32_t gm_tpl69qlgb4nvkqp_i[];
extern const gm_tmpl_piece gm_tpl69qlgb4nvkqp_p[];
extern const gm_spec *const gm_tpl69qlgb4nvkqp_s[];
extern const gm_tmpl_piece gm_tpl6d7dqphpmhs7_p[];
extern const uint32_t gm_tpl6e64glr8mpiv_i[];
extern const gm_spec *const gm_tpl6f612gert49l_s[];
extern const gm_tmpl gm_tpl6gc9e2atg845;
extern const uint32_t gm_tpl6gc9e2atg845_i[];
extern const gm_tmpl_piece gm_tpl6gc9e2atg845_p[];
extern const gm_spec *const gm_tpl6gc9e2atg845_s[];
extern const gm_tmpl gm_tpl6lgf07g31gim;
extern const uint32_t gm_tpl6lgf07g31gim_i[];
extern const gm_tmpl_piece gm_tpl6lgf07g31gim_p[];
extern const gm_spec *const gm_tpl6lgf07g31gim_s[];
extern const gm_tmpl_piece gm_tpl6nq0lpkkblpc_p[];
extern const gm_tmpl_piece gm_tpl6qj65gvm8vp3_p[];
extern const uint32_t gm_tpl6tarij4067fr_i[];
extern const gm_tmpl_piece gm_tpl6vbod7vja73l_p[];
extern const gm_tmpl gm_tpl713oonjl3hb2;
extern const uint32_t gm_tpl713oonjl3hb2_i[];
extern const gm_tmpl_piece gm_tpl713oonjl3hb2_p[];
extern const gm_spec *const gm_tpl713oonjl3hb2_s[];
extern const gm_tmpl gm_tpl725frec6ncea;
extern const uint32_t gm_tpl725frec6ncea_i[];
extern const gm_tmpl_piece gm_tpl725frec6ncea_p[];
extern const gm_spec *const gm_tpl725frec6ncea_s[];
extern const gm_spec *const gm_tpl73dfrd33duqe_s[];
extern const uint32_t gm_tpl75d11no80fsi_i[];
extern const gm_tmpl_piece gm_tpl75d11no80fsi_p[];
extern const uint32_t gm_tpl76mlv2nmth18_i[];
extern const gm_tmpl_piece gm_tpl7da8g7lhjmr1_p[];
extern const gm_spec *const gm_tpl7eeir95ujdvn_s[];
extern const uint32_t gm_tpl7f353bgqsspm_i[];
extern const gm_tmpl gm_tpl7kmb2inm0gau;
extern const uint32_t gm_tpl7kmb2inm0gau_i[];
extern const gm_tmpl_piece gm_tpl7kmb2inm0gau_p[];
extern const gm_spec *const gm_tpl7kmb2inm0gau_s[];
extern const gm_tmpl gm_tpl7kp6007qjdtb;
extern const uint32_t gm_tpl7kp6007qjdtb_i[];
extern const gm_tmpl_piece gm_tpl7kp6007qjdtb_p[];
extern const gm_spec *const gm_tpl7kp6007qjdtb_s[];
extern const gm_tmpl gm_tpl7o4acs2tt6pp;
extern const uint32_t gm_tpl7o4acs2tt6pp_i[];
extern const gm_tmpl_piece gm_tpl7o4acs2tt6pp_p[];
extern const gm_spec *const gm_tpl7o4acs2tt6pp_s[];
extern const gm_tmpl gm_tpl7oj2vfshts60;
extern const uint32_t gm_tpl7oj2vfshts60_i[];
extern const gm_tmpl_piece gm_tpl7oj2vfshts60_p[];
extern const gm_spec *const gm_tpl7oj2vfshts60_s[];
extern const gm_tmpl gm_tpl7pm1mtuteh6j;
extern const uint32_t gm_tpl7pm1mtuteh6j_i[];
extern const gm_tmpl_piece gm_tpl7pm1mtuteh6j_p[];
extern const gm_spec *const gm_tpl7pm1mtuteh6j_s[];
extern const uint32_t gm_tpl7qhjt2sh6hk9_i[];
extern const gm_spec *const gm_tpl7umtk166uvmr_s[];
extern const gm_tmpl gm_tpl82mi3mv6t0is;
extern const uint32_t gm_tpl82mi3mv6t0is_i[];
extern const gm_tmpl_piece gm_tpl82mi3mv6t0is_p[];
extern const gm_spec *const gm_tpl82mi3mv6t0is_s[];
extern const uint32_t gm_tpl83rrg6kuoi28_i[];
extern const gm_tmpl_piece gm_tpl84h7350ko1q9_p[];
extern const gm_spec *const gm_tpl84h7350ko1q9_s[];
extern const gm_tmpl gm_tpl87nh31l9js4u;
extern const uint32_t gm_tpl87nh31l9js4u_i[];
extern const gm_tmpl_piece gm_tpl87nh31l9js4u_p[];
extern const gm_spec *const gm_tpl87nh31l9js4u_s[];
extern const uint32_t gm_tpl8c0nr5c8mas7_i[];
extern const gm_tmpl gm_tpl8e3bstsiunnf;
extern const uint32_t gm_tpl8e3bstsiunnf_i[];
extern const gm_tmpl_piece gm_tpl8e3bstsiunnf_p[];
extern const gm_spec *const gm_tpl8e3bstsiunnf_s[];
extern const uint32_t gm_tpl8eucsm7tjmm0_i[];
extern const gm_tmpl_piece gm_tpl8n8tqc0am7tv_p[];
extern const gm_tmpl gm_tpl8q4oglbimjm0;
extern const uint32_t gm_tpl8q4oglbimjm0_i[];
extern const gm_tmpl_piece gm_tpl8q4oglbimjm0_p[];
extern const gm_spec *const gm_tpl8q4oglbimjm0_s[];
extern const uint32_t gm_tpl8s8bnem30e1s_i[];
extern const gm_spec *const gm_tpl97n87h3pcva1_s[];
extern const gm_tmpl_piece gm_tpl9aq9a9o4f6b1_p[];
extern const gm_spec *const gm_tpl9aq9a9o4f6b1_s[];
extern const gm_tmpl gm_tpl9d1siq0c9pir;
extern const uint32_t gm_tpl9d1siq0c9pir_i[];
extern const gm_tmpl_piece gm_tpl9d1siq0c9pir_p[];
extern const gm_spec *const gm_tpl9d1siq0c9pir_s[];
extern const gm_tmpl_piece gm_tpl9d622ubds6jn_p[];
extern const gm_tmpl gm_tpl9e18q8to9md2;
extern const uint32_t gm_tpl9e18q8to9md2_i[];
extern const gm_tmpl_piece gm_tpl9e18q8to9md2_p[];
extern const gm_spec *const gm_tpl9e18q8to9md2_s[];
extern const gm_tmpl gm_tpl9fn8oj7nnnsq;
extern const uint32_t gm_tpl9fn8oj7nnnsq_i[];
extern const gm_tmpl_piece gm_tpl9fn8oj7nnnsq_p[];
extern const gm_spec *const gm_tpl9fn8oj7nnnsq_s[];
extern const gm_tmpl_piece gm_tpl9ft3vu1e30uh_p[];
extern const gm_spec *const gm_tpl9jjhckj7f3cl_s[];
extern const gm_tmpl_piece gm_tpl9kt3nn7p3a92_p[];
extern const gm_tmpl gm_tpl9red218f96cc;
extern const uint32_t gm_tpl9red218f96cc_i[];
extern const gm_tmpl_piece gm_tpl9red218f96cc_p[];
extern const gm_spec *const gm_tpl9red218f96cc_s[];
extern const uint32_t gm_tpl9rm8d4b25q2c_i[];
extern const gm_tmpl gm_tpl9rp34se77v4o;
extern const uint32_t gm_tpl9rp34se77v4o_i[];
extern const gm_tmpl_piece gm_tpl9rp34se77v4o_p[];
extern const gm_spec *const gm_tpl9rp34se77v4o_s[];
extern const gm_tmpl gm_tpl9v8qcr7jilen;
extern const uint32_t gm_tpl9v8qcr7jilen_i[];
extern const gm_tmpl_piece gm_tpl9v8qcr7jilen_p[];
extern const gm_spec *const gm_tpl9v8qcr7jilen_s[];
extern const uint32_t gm_tpla0dc0a9b9i8b_i[];
extern const gm_spec *const gm_tpla0dc0a9b9i8b_s[];
extern const gm_spec *const gm_tpla0ldfomuin4r_s[];
extern const gm_tmpl_piece gm_tpla5rqmr49dnnk_p[];
extern const gm_tmpl gm_tpla74als5inv2i;
extern const uint32_t gm_tpla74als5inv2i_i[];
extern const gm_tmpl_piece gm_tpla74als5inv2i_p[];
extern const gm_spec *const gm_tpla74als5inv2i_s[];
extern const gm_tmpl gm_tpla7fg14q9gk8f;
extern const uint32_t gm_tpla7fg14q9gk8f_i[];
extern const gm_tmpl_piece gm_tpla7fg14q9gk8f_p[];
extern const gm_spec *const gm_tpla7fg14q9gk8f_s[];
extern const gm_tmpl_piece gm_tplad88kt6677ij_p[];
extern const gm_tmpl_piece gm_tplaemahh05v026_p[];
extern const gm_tmpl_piece gm_tplahe2bplk207i_p[];
extern const gm_tmpl gm_tplahe50smef36f;
extern const uint32_t gm_tplahe50smef36f_i[];
extern const gm_tmpl_piece gm_tplahe50smef36f_p[];
extern const gm_spec *const gm_tplahe50smef36f_s[];
extern const uint32_t gm_tplak7vr9q0b05e_i[];
extern const gm_tmpl gm_tplaljstchd88ft;
extern const uint32_t gm_tplaljstchd88ft_i[];
extern const gm_tmpl_piece gm_tplaljstchd88ft_p[];
extern const gm_spec *const gm_tplaljstchd88ft_s[];
extern const gm_tmpl gm_tplap4dl087fd4l;
extern const uint32_t gm_tplap4dl087fd4l_i[];
extern const gm_tmpl_piece gm_tplap4dl087fd4l_p[];
extern const gm_spec *const gm_tplap4dl087fd4l_s[];
extern const gm_tmpl_piece gm_tplb2s3lfi50rhi_p[];
extern const gm_tmpl gm_tplb4rog3tmrj9n;
extern const uint32_t gm_tplb4rog3tmrj9n_i[];
extern const gm_tmpl_piece gm_tplb4rog3tmrj9n_p[];
extern const gm_spec *const gm_tplb4rog3tmrj9n_s[];
extern const gm_spec *const gm_tplbahlus43pmvm_s[];
extern const uint32_t gm_tplbcublle8ivup_i[];
extern const uint32_t gm_tplbfdkthp45ai4_i[];
extern const uint32_t gm_tplbj4npuroda3f_i[];
extern const gm_tmpl_piece gm_tplbm5ip0ejsndh_p[];
extern const uint32_t gm_tplbmcpcu1c6osb_i[];
extern const gm_spec *const gm_tplbnm8984s77af_s[];
extern const uint32_t gm_tplbntf5vbeo67s_i[];
extern const gm_spec *const gm_tplbntf5vbeo67s_s[];
extern const gm_tmpl gm_tplbo073da84pkc;
extern const uint32_t gm_tplbo073da84pkc_i[];
extern const gm_tmpl_piece gm_tplbo073da84pkc_p[];
extern const gm_spec *const gm_tplbo073da84pkc_s[];
extern const gm_tmpl gm_tplbqqnfekph537;
extern const uint32_t gm_tplbqqnfekph537_i[];
extern const gm_tmpl_piece gm_tplbqqnfekph537_p[];
extern const gm_spec *const gm_tplbqqnfekph537_s[];
extern const gm_tmpl gm_tplbr4481icc4dg;
extern const uint32_t gm_tplbr4481icc4dg_i[];
extern const gm_tmpl_piece gm_tplbr4481icc4dg_p[];
extern const gm_spec *const gm_tplbr4481icc4dg_s[];
extern const gm_tmpl_piece gm_tplbr5d1kr4l84u_p[];
extern const uint32_t gm_tplc0d2186db2jt_i[];
extern const gm_tmpl_piece gm_tplc1emmpcosf7b_p[];
extern const uint32_t gm_tplc47d0vivqs48_i[];
extern const gm_spec *const gm_tplc47d0vivqs48_s[];
extern const uint32_t gm_tplc5cre0uqposd_i[];
extern const gm_tmpl_piece gm_tplc602b53sq3fq_p[];
extern const gm_tmpl_piece gm_tplc809u7fr7kg6_p[];
extern const gm_tmpl_piece gm_tplcb1495nujsb7_p[];
extern const gm_spec *const gm_tplcein5d5pq2cs_s[];
extern const gm_tmpl_piece gm_tplck20jih4okbk_p[];
extern const gm_spec *const gm_tplck4jpb6nd99p_s[];
extern const gm_tmpl gm_tplcne9d7171tqp;
extern const uint32_t gm_tplcne9d7171tqp_i[];
extern const gm_tmpl_piece gm_tplcne9d7171tqp_p[];
extern const gm_spec *const gm_tplcne9d7171tqp_s[];
extern const gm_spec *const gm_tplcnvlhj00qs0h_s[];
extern const gm_tmpl_piece gm_tplcodktjps2a5r_p[];
extern const gm_tmpl_piece gm_tplcq107msa8ktd_p[];
extern const uint32_t gm_tplcssa18c20t1h_i[];
extern const gm_tmpl gm_tpld2oe6ri57dvm;
extern const uint32_t gm_tpld2oe6ri57dvm_i[];
extern const gm_tmpl_piece gm_tpld2oe6ri57dvm_p[];
extern const gm_spec *const gm_tpld2oe6ri57dvm_s[];
extern const gm_spec *const gm_tpld47p9te8ar36_s[];
extern const gm_tmpl gm_tpld6a9rk5r1ghn;
extern const uint32_t gm_tpld6a9rk5r1ghn_i[];
extern const gm_tmpl_piece gm_tpld6a9rk5r1ghn_p[];
extern const gm_spec *const gm_tpld6a9rk5r1ghn_s[];
extern const gm_spec *const gm_tpld7ebjjnpmsr0_s[];
extern const uint32_t gm_tplde4760b0jcjn_i[];
extern const gm_tmpl gm_tpldfm52le63mtn;
extern const uint32_t gm_tpldfm52le63mtn_i[];
extern const gm_tmpl_piece gm_tpldfm52le63mtn_p[];
extern const gm_spec *const gm_tpldfm52le63mtn_s[];
extern const gm_tmpl gm_tpldg1m204qb08c;
extern const uint32_t gm_tpldg1m204qb08c_i[];
extern const gm_tmpl_piece gm_tpldg1m204qb08c_p[];
extern const gm_spec *const gm_tpldg1m204qb08c_s[];
extern const gm_tmpl gm_tpldi9jj8a80irn;
extern const uint32_t gm_tpldi9jj8a80irn_i[];
extern const gm_tmpl_piece gm_tpldi9jj8a80irn_p[];
extern const gm_spec *const gm_tpldi9jj8a80irn_s[];
extern const gm_spec *const gm_tpldmf341p6a4v3_s[];
extern const gm_spec *const gm_tpldnca4vvdfaim_s[];
extern const uint32_t gm_tpldsui47p71ms3_i[];
extern const gm_tmpl_piece gm_tpldti7tgsj3l9q_p[];
extern const gm_tmpl gm_tple23ed5kepfqi;
extern const uint32_t gm_tple23ed5kepfqi_i[];
extern const gm_tmpl_piece gm_tple23ed5kepfqi_p[];
extern const gm_spec *const gm_tple23ed5kepfqi_s[];
extern const gm_tmpl gm_tple34dj6br49e3;
extern const uint32_t gm_tple34dj6br49e3_i[];
extern const gm_tmpl_piece gm_tple34dj6br49e3_p[];
extern const gm_spec *const gm_tple34dj6br49e3_s[];
extern const gm_tmpl gm_tple41tg2t64d1i;
extern const uint32_t gm_tple41tg2t64d1i_i[];
extern const gm_tmpl_piece gm_tple41tg2t64d1i_p[];
extern const gm_spec *const gm_tple41tg2t64d1i_s[];
extern const gm_tmpl_piece gm_tple59d4hgjgp3n_p[];
extern const gm_spec *const gm_tple7ipevcaonst_s[];
extern const gm_tmpl gm_tple7l1inipu3bb;
extern const uint32_t gm_tple7l1inipu3bb_i[];
extern const gm_tmpl_piece gm_tple7l1inipu3bb_p[];
extern const gm_spec *const gm_tple7l1inipu3bb_s[];
extern const gm_spec *const gm_tple87ca4est7gh_s[];
extern const uint32_t gm_tplec2d6tt24j0q_i[];
extern const uint32_t gm_tpleg5aqdp4emfg_i[];
extern const gm_tmpl_piece gm_tpleg5aqdp4emfg_p[];
extern const gm_tmpl_piece gm_tpleiji4s5drk3o_p[];
extern const gm_tmpl gm_tpleiompgmn2730;
extern const uint32_t gm_tpleiompgmn2730_i[];
extern const gm_tmpl_piece gm_tpleiompgmn2730_p[];
extern const gm_spec *const gm_tpleiompgmn2730_s[];
extern const gm_spec *const gm_tplejlojqust5va_s[];
extern const uint32_t gm_tplemu1bmibr9ve_i[];
extern const gm_tmpl gm_tplengfdkso35ua;
extern const uint32_t gm_tplengfdkso35ua_i[];
extern const gm_tmpl_piece gm_tplengfdkso35ua_p[];
extern const gm_spec *const gm_tplengfdkso35ua_s[];
extern const gm_tmpl gm_tpleo7934k1qvrc;
extern const uint32_t gm_tpleo7934k1qvrc_i[];
extern const gm_tmpl_piece gm_tpleo7934k1qvrc_p[];
extern const gm_spec *const gm_tpleo7934k1qvrc_s[];
extern const gm_spec *const gm_tpleonu21sc9fi7_s[];
extern const gm_tmpl gm_tplep4rfqi7to9g;
extern const uint32_t gm_tplep4rfqi7to9g_i[];
extern const gm_tmpl_piece gm_tplep4rfqi7to9g_p[];
extern const gm_spec *const gm_tplep4rfqi7to9g_s[];
extern const gm_tmpl gm_tpleugrd3m4ci89;
extern const uint32_t gm_tpleugrd3m4ci89_i[];
extern const gm_tmpl_piece gm_tpleugrd3m4ci89_p[];
extern const gm_spec *const gm_tpleugrd3m4ci89_s[];
extern const gm_tmpl gm_tplf0gekbh2mtku;
extern const uint32_t gm_tplf0gekbh2mtku_i[];
extern const gm_tmpl_piece gm_tplf0gekbh2mtku_p[];
extern const gm_spec *const gm_tplf0gekbh2mtku_s[];
extern const gm_tmpl_piece gm_tplf2fho9tvid0p_p[];
extern const gm_tmpl gm_tplf47ic67et8nk;
extern const uint32_t gm_tplf47ic67et8nk_i[];
extern const gm_tmpl_piece gm_tplf47ic67et8nk_p[];
extern const gm_spec *const gm_tplf47ic67et8nk_s[];
extern const gm_spec *const gm_tplf6770ieb5fa8_s[];
extern const gm_tmpl_piece gm_tplf9jp9gfh0eik_p[];
extern const uint32_t gm_tplf9q60in6m019_i[];
extern const gm_tmpl gm_tplfc08pcq9dhq6;
extern const uint32_t gm_tplfc08pcq9dhq6_i[];
extern const gm_tmpl_piece gm_tplfc08pcq9dhq6_p[];
extern const gm_spec *const gm_tplfc08pcq9dhq6_s[];
extern const gm_spec *const gm_tplfc5euhhi8t98_s[];
extern const gm_spec *const gm_tplfc7pk3lpk6ih_s[];
extern const gm_tmpl gm_tplffkq5ue6h7rm;
extern const uint32_t gm_tplffkq5ue6h7rm_i[];
extern const gm_tmpl_piece gm_tplffkq5ue6h7rm_p[];
extern const gm_spec *const gm_tplffkq5ue6h7rm_s[];
extern const gm_tmpl gm_tplfl8u4bjhlh1k;
extern const uint32_t gm_tplfl8u4bjhlh1k_i[];
extern const gm_tmpl_piece gm_tplfl8u4bjhlh1k_p[];
extern const gm_spec *const gm_tplfl8u4bjhlh1k_s[];
extern const gm_tmpl gm_tplfmqnc0q3nc41;
extern const uint32_t gm_tplfmqnc0q3nc41_i[];
extern const gm_tmpl_piece gm_tplfmqnc0q3nc41_p[];
extern const gm_spec *const gm_tplfmqnc0q3nc41_s[];
extern const gm_tmpl gm_tplfpi7koctqa7b;
extern const uint32_t gm_tplfpi7koctqa7b_i[];
extern const gm_tmpl_piece gm_tplfpi7koctqa7b_p[];
extern const gm_spec *const gm_tplfpi7koctqa7b_s[];
extern const uint32_t gm_tplfsstr25ojml5_i[];
extern const gm_spec *const gm_tplg05c24rh8peq_s[];
extern const uint32_t gm_tplg3ifbt1a32e1_i[];
extern const gm_spec *const gm_tplg7bh9jeid72i_s[];
extern const gm_spec *const gm_tplg9fiebfrg07k_s[];
extern const gm_tmpl_piece gm_tplghi16hba81gr_p[];
extern const gm_tmpl gm_tplgj9d3igk4i62;
extern const uint32_t gm_tplgj9d3igk4i62_i[];
extern const gm_tmpl_piece gm_tplgj9d3igk4i62_p[];
extern const gm_spec *const gm_tplgj9d3igk4i62_s[];
extern const uint32_t gm_tplgm3gpate6ntg_i[];
extern const gm_tmpl gm_tplgm9vv1vtdqi9;
extern const uint32_t gm_tplgm9vv1vtdqi9_i[];
extern const gm_tmpl_piece gm_tplgm9vv1vtdqi9_p[];
extern const gm_spec *const gm_tplgm9vv1vtdqi9_s[];
extern const gm_spec *const gm_tplgp08d1iih1si_s[];
extern const gm_spec *const gm_tplgs2l60s65hm3_s[];
extern const gm_tmpl gm_tplgvu725182gad;
extern const uint32_t gm_tplgvu725182gad_i[];
extern const gm_tmpl_piece gm_tplgvu725182gad_p[];
extern const gm_spec *const gm_tplgvu725182gad_s[];
extern const gm_tmpl gm_tplh05i67kfcnal;
extern const uint32_t gm_tplh05i67kfcnal_i[];
extern const gm_tmpl_piece gm_tplh05i67kfcnal_p[];
extern const gm_spec *const gm_tplh05i67kfcnal_s[];
extern const uint32_t gm_tplh1ftcjvggl75_i[];
extern const gm_spec *const gm_tplh44tsrebev3j_s[];
extern const gm_tmpl_piece gm_tplh5ff53j0j0d2_p[];
extern const gm_tmpl gm_tplh7231rl9trm2;
extern const uint32_t gm_tplh7231rl9trm2_i[];
extern const gm_tmpl_piece gm_tplh7231rl9trm2_p[];
extern const gm_spec *const gm_tplh7231rl9trm2_s[];
extern const uint32_t gm_tplh7ffbsfnitkh_i[];
extern const gm_tmpl_piece gm_tplh8soes50a6ps_p[];
extern const gm_spec *const gm_tplh8soes50a6ps_s[];
extern const gm_spec *const gm_tplhciekfbsqng7_s[];
extern const gm_spec *const gm_tplhfdokrq767sh_s[];
extern const gm_tmpl_piece gm_tplhojm4dgu514i_p[];
extern const gm_tmpl_piece gm_tplhos3sjrj7v9v_p[];
extern const gm_tmpl_piece gm_tplhsjoaouq0t9r_p[];
extern const uint32_t gm_tplhsmbcv8t80v3_i[];
extern const uint32_t gm_tplhtbs9350pjmq_i[];
extern const gm_tmpl_piece gm_tplhu5cefj26aau_p[];
extern const uint32_t gm_tplhv087vo2q53g_i[];
extern const uint32_t gm_tpli0tmonaamd45_i[];
extern const gm_tmpl_piece gm_tpli1qpa76dm073_p[];
extern const gm_tmpl_piece gm_tpli3i5m2srtl1a_p[];
extern const gm_tmpl gm_tpli3v24a6u14sa;
extern const uint32_t gm_tpli3v24a6u14sa_i[];
extern const gm_tmpl_piece gm_tpli3v24a6u14sa_p[];
extern const gm_spec *const gm_tpli3v24a6u14sa_s[];
extern const gm_tmpl gm_tpli8aunvo88ks7;
extern const uint32_t gm_tpli8aunvo88ks7_i[];
extern const gm_tmpl_piece gm_tpli8aunvo88ks7_p[];
extern const gm_spec *const gm_tpli8aunvo88ks7_s[];
extern const gm_tmpl_piece gm_tpli8i2223b0cge_p[];
extern const uint32_t gm_tpli9uflldtkfq3_i[];
extern const gm_spec *const gm_tplicmhpq9e6sbc_s[];
extern const uint32_t gm_tplif9lfomksqi9_i[];
extern const gm_tmpl gm_tpliig5tr0gjn5a;
extern const uint32_t gm_tpliig5tr0gjn5a_i[];
extern const gm_tmpl_piece gm_tpliig5tr0gjn5a_p[];
extern const gm_spec *const gm_tpliig5tr0gjn5a_s[];
extern const uint32_t gm_tplijibrlknrr0j_i[];
extern const gm_spec *const gm_tplijibrlknrr0j_s[];
extern const gm_spec *const gm_tplip1v4sd2477s_s[];
extern const uint32_t gm_tpliucrr7pqi5es_i[];
extern const gm_tmpl_piece gm_tpliufjdlri3svp_p[];
extern const gm_tmpl gm_tplj2nt5hsf4u73;
extern const uint32_t gm_tplj2nt5hsf4u73_i[];
extern const gm_tmpl_piece gm_tplj2nt5hsf4u73_p[];
extern const gm_spec *const gm_tplj2nt5hsf4u73_s[];
extern const gm_tmpl gm_tplj4gqj9p0fguq;
extern const uint32_t gm_tplj4gqj9p0fguq_i[];
extern const gm_tmpl_piece gm_tplj4gqj9p0fguq_p[];
extern const gm_spec *const gm_tplj4gqj9p0fguq_s[];
extern const gm_tmpl_piece gm_tplj57b11lvidge_p[];
extern const uint32_t gm_tplj6bgc315nev3_i[];
extern const gm_spec *const gm_tplj6ss1j7sgouf_s[];
extern const gm_tmpl gm_tplj7a4hf9tva3v;
extern const uint32_t gm_tplj7a4hf9tva3v_i[];
extern const gm_tmpl_piece gm_tplj7a4hf9tva3v_p[];
extern const gm_spec *const gm_tplj7a4hf9tva3v_s[];
extern const gm_tmpl gm_tplj8iadiucj6so;
extern const uint32_t gm_tplj8iadiucj6so_i[];
extern const gm_tmpl_piece gm_tplj8iadiucj6so_p[];
extern const gm_spec *const gm_tplj8iadiucj6so_s[];
extern const gm_spec *const gm_tplj92mk62u70db_s[];
extern const gm_spec *const gm_tplj9vh1qm5m031_s[];
extern const gm_tmpl_piece gm_tpljbco1er3agg5_p[];
extern const gm_spec *const gm_tpljd9codq72bc9_s[];
extern const uint32_t gm_tpljm82793skdqj_i[];
extern const gm_tmpl gm_tpljnlsd7076tqd;
extern const uint32_t gm_tpljnlsd7076tqd_i[];
extern const gm_tmpl_piece gm_tpljnlsd7076tqd_p[];
extern const gm_spec *const gm_tpljnlsd7076tqd_s[];
extern const gm_tmpl_piece gm_tpljtd2ora02kne_p[];
extern const uint32_t gm_tpljucl1tv02je2_i[];
extern const uint32_t gm_tpljueetjft1ril_i[];
extern const gm_spec *const gm_tpljv32on6ui3vn_s[];
extern const gm_tmpl gm_tplk1a5101vtct2;
extern const uint32_t gm_tplk1a5101vtct2_i[];
extern const gm_tmpl_piece gm_tplk1a5101vtct2_p[];
extern const gm_spec *const gm_tplk1a5101vtct2_s[];
extern const gm_tmpl_piece gm_tplk1botso018is_p[];
extern const gm_spec *const gm_tplk1botso018is_s[];
extern const gm_spec *const gm_tplk5t5jhqqvnff_s[];
extern const gm_tmpl_piece gm_tplk6g6bjh5rkat_p[];
extern const gm_tmpl gm_tplkaran1m5lpqm;
extern const uint32_t gm_tplkaran1m5lpqm_i[];
extern const gm_tmpl_piece gm_tplkaran1m5lpqm_p[];
extern const gm_spec *const gm_tplkaran1m5lpqm_s[];
extern const gm_tmpl_piece gm_tplkd07482m1uv1_p[];
extern const gm_tmpl_piece gm_tplkfag0fic60vv_p[];
extern const gm_spec *const gm_tplkh4k0ikfsmp6_s[];
extern const gm_tmpl_piece gm_tplkm7hvhnk1mpd_p[];
extern const gm_tmpl_piece gm_tplknfbq49i74sp_p[];
extern const gm_tmpl_piece gm_tplkodpfg3ik1kh_p[];
extern const gm_tmpl gm_tplkv6ui0mqvq2g;
extern const uint32_t gm_tplkv6ui0mqvq2g_i[];
extern const gm_tmpl_piece gm_tplkv6ui0mqvq2g_p[];
extern const gm_spec *const gm_tplkv6ui0mqvq2g_s[];
extern const gm_tmpl gm_tplkvqpieru7v5v;
extern const uint32_t gm_tplkvqpieru7v5v_i[];
extern const gm_tmpl_piece gm_tplkvqpieru7v5v_p[];
extern const gm_spec *const gm_tplkvqpieru7v5v_s[];
extern const uint32_t gm_tpll408251sp58f_i[];
extern const gm_tmpl gm_tpll598l7v772rm;
extern const uint32_t gm_tpll598l7v772rm_i[];
extern const gm_tmpl_piece gm_tpll598l7v772rm_p[];
extern const gm_spec *const gm_tpll598l7v772rm_s[];
extern const gm_tmpl_piece gm_tpll738pfnpjq8c_p[];
extern const uint32_t gm_tpllak8uc09ui7v_i[];
extern const gm_spec *const gm_tpllf7nufk7lvkm_s[];
extern const uint32_t gm_tplljgqo309tg8i_i[];
extern const gm_spec *const gm_tpllm39516ci1mu_s[];
extern const gm_tmpl_piece gm_tpllm484u6fuiq3_p[];
extern const uint32_t gm_tpllmseu8g0oa4p_i[];
extern const gm_spec *const gm_tpllni7ogbav7ln_s[];
extern const uint32_t gm_tpllp788bsiqs1r_i[];
extern const gm_tmpl_piece gm_tpllqbinchipsao_p[];
extern const uint32_t gm_tplm01msh3jahhc_i[];
extern const gm_tmpl_piece gm_tplm01msh3jahhc_p[];
extern const gm_tmpl gm_tplm0hmbm6de8ke;
extern const uint32_t gm_tplm0hmbm6de8ke_i[];
extern const gm_tmpl_piece gm_tplm0hmbm6de8ke_p[];
extern const gm_spec *const gm_tplm0hmbm6de8ke_s[];
extern const gm_tmpl_piece gm_tplm26197gg11b1_p[];
extern const uint32_t gm_tplm4g02ceml4qq_i[];
extern const uint32_t gm_tplm7tetbq1snr9_i[];
extern const gm_tmpl gm_tplmeuuf37dghpi;
extern const uint32_t gm_tplmeuuf37dghpi_i[];
extern const gm_tmpl_piece gm_tplmeuuf37dghpi_p[];
extern const gm_spec *const gm_tplmeuuf37dghpi_s[];
extern const gm_tmpl gm_tplmf8455dp92a3;
extern const uint32_t gm_tplmf8455dp92a3_i[];
extern const gm_tmpl_piece gm_tplmf8455dp92a3_p[];
extern const gm_spec *const gm_tplmf8455dp92a3_s[];
extern const uint32_t gm_tplmg7sb8gq6o3a_i[];
extern const gm_tmpl_piece gm_tplmgfdkn914lr7_p[];
extern const gm_spec *const gm_tplmh3jfplam66u_s[];
extern const gm_spec *const gm_tplmj3d4h2pi7q3_s[];
extern const gm_tmpl gm_tplmjp2t6uo60tb;
extern const uint32_t gm_tplmjp2t6uo60tb_i[];
extern const gm_tmpl_piece gm_tplmjp2t6uo60tb_p[];
extern const gm_spec *const gm_tplmjp2t6uo60tb_s[];
extern const gm_tmpl_piece gm_tplmkb4jrr2jqel_p[];
extern const gm_tmpl gm_tplmm8hld32929h;
extern const uint32_t gm_tplmm8hld32929h_i[];
extern const gm_tmpl_piece gm_tplmm8hld32929h_p[];
extern const gm_spec *const gm_tplmm8hld32929h_s[];
extern const uint32_t gm_tplmnlel5aohei6_i[];
extern const uint32_t gm_tplmo1fik79j6ea_i[];
extern const gm_tmpl gm_tplmoo8v17lb0ql;
extern const uint32_t gm_tplmoo8v17lb0ql_i[];
extern const gm_tmpl_piece gm_tplmoo8v17lb0ql_p[];
extern const gm_spec *const gm_tplmoo8v17lb0ql_s[];
extern const gm_tmpl gm_tplmpc7ghuokash;
extern const uint32_t gm_tplmpc7ghuokash_i[];
extern const gm_tmpl_piece gm_tplmpc7ghuokash_p[];
extern const gm_spec *const gm_tplmpc7ghuokash_s[];
extern const gm_spec *const gm_tplmqflu0tp0eas_s[];
extern const gm_tmpl gm_tplmvdorhbvm2qt;
extern const uint32_t gm_tplmvdorhbvm2qt_i[];
extern const gm_tmpl_piece gm_tplmvdorhbvm2qt_p[];
extern const gm_spec *const gm_tplmvdorhbvm2qt_s[];
extern const gm_tmpl gm_tpln1554he46gkc;
extern const uint32_t gm_tpln1554he46gkc_i[];
extern const gm_tmpl_piece gm_tpln1554he46gkc_p[];
extern const gm_spec *const gm_tpln1554he46gkc_s[];
extern const uint32_t gm_tpln1ol2o7bp7d9_i[];
extern const gm_tmpl_piece gm_tpln38mjgenps81_p[];
extern const gm_spec *const gm_tpln8ual3f7nvfq_s[];
extern const uint32_t gm_tplnbsaptme3355_i[];
extern const gm_tmpl_piece gm_tplncn0njcasr6v_p[];
extern const gm_spec *const gm_tplncqge1lihp58_s[];
extern const uint32_t gm_tplncscrjg4euhr_i[];
extern const gm_tmpl gm_tplneoolql7n1n7;
extern const uint32_t gm_tplneoolql7n1n7_i[];
extern const gm_tmpl_piece gm_tplneoolql7n1n7_p[];
extern const gm_spec *const gm_tplneoolql7n1n7_s[];
extern const uint32_t gm_tplngknbnp9i821_i[];
extern const gm_tmpl_piece gm_tplngknbnp9i821_p[];
extern const uint32_t gm_tplnkb386hrc6va_i[];
extern const gm_spec *const gm_tplnl7d4k0qgogq_s[];
extern const gm_tmpl_piece gm_tplnnlu3i25296k_p[];
extern const gm_tmpl_piece gm_tplnodn319tb55r_p[];
extern const gm_tmpl_piece gm_tplnokap11rv9jr_p[];
extern const uint32_t gm_tplnv17naljkeai_i[];
extern const uint32_t gm_tplo203818ggfa8_i[];
extern const gm_spec *const gm_tplo38nq02vgfo5_s[];
extern const gm_spec *const gm_tplo4mr4l55q97r_s[];
extern const gm_tmpl_piece gm_tplo66949vs5pfo_p[];
extern const uint32_t gm_tplo9jqsuhc8mto_i[];
extern const gm_tmpl_piece gm_tplob0n62u6gqqu_p[];
extern const uint32_t gm_tploc8iqi9f2el1_i[];
extern const uint32_t gm_tplodcipjau6eqr_i[];
extern const gm_spec *const gm_tplodl7i2apj0bs_s[];
extern const uint32_t gm_tplofbca76togmi_i[];
extern const uint32_t gm_tplogtdrvl783rp_i[];
extern const gm_tmpl_piece gm_tplogtdrvl783rp_p[];
extern const gm_spec *const gm_tplolnkad3lslng_s[];
extern const gm_tmpl gm_tplom6fga2t4kfv;
extern const uint32_t gm_tplom6fga2t4kfv_i[];
extern const gm_tmpl_piece gm_tplom6fga2t4kfv_p[];
extern const gm_spec *const gm_tplom6fga2t4kfv_s[];
extern const gm_spec *const gm_tplomrgvu31uqof_s[];
extern const gm_tmpl gm_tplopbg40ai4id4;
extern const uint32_t gm_tplopbg40ai4id4_i[];
extern const gm_tmpl_piece gm_tplopbg40ai4id4_p[];
extern const gm_spec *const gm_tplopbg40ai4id4_s[];
extern const uint32_t gm_tplopmhgmch9jsj_i[];
extern const gm_tmpl_piece gm_tplopnhfma5is23_p[];
extern const gm_tmpl gm_tplovio05rtno6h;
extern const uint32_t gm_tplovio05rtno6h_i[];
extern const gm_tmpl_piece gm_tplovio05rtno6h_p[];
extern const gm_spec *const gm_tplovio05rtno6h_s[];
extern const gm_tmpl gm_tplovoda71kp04v;
extern const uint32_t gm_tplovoda71kp04v_i[];
extern const gm_tmpl_piece gm_tplovoda71kp04v_p[];
extern const gm_spec *const gm_tplovoda71kp04v_s[];
extern const gm_tmpl_piece gm_tplp3856qa72vhf_p[];
extern const uint32_t gm_tplp3l2s17nqpoi_i[];
extern const gm_spec *const gm_tplp5mnidu5m01d_s[];
extern const gm_spec *const gm_tplp72dgv8cvduk_s[];
extern const gm_tmpl_piece gm_tplp7srseh4nakh_p[];
extern const gm_spec *const gm_tplp81h2rbu9gd2_s[];
extern const gm_spec *const gm_tplp93m8c6u3nrp_s[];
extern const uint32_t gm_tplpa402pkgji4o_i[];
extern const uint32_t gm_tplpaq33rl4cnb8_i[];
extern const gm_spec *const gm_tplpcjaq35mrruk_s[];
extern const uint32_t gm_tplpehi2hdi7j7m_i[];
extern const gm_spec *const gm_tplpehi2hdi7j7m_s[];
extern const gm_spec *const gm_tplpf7ckn15kjth_s[];
extern const gm_tmpl gm_tplpkv0id9984vo;
extern const uint32_t gm_tplpkv0id9984vo_i[];
extern const gm_tmpl_piece gm_tplpkv0id9984vo_p[];
extern const gm_spec *const gm_tplpkv0id9984vo_s[];
extern const gm_tmpl gm_tplpkvu14cg936d;
extern const uint32_t gm_tplpkvu14cg936d_i[];
extern const gm_tmpl_piece gm_tplpkvu14cg936d_p[];
extern const gm_spec *const gm_tplpkvu14cg936d_s[];
extern const gm_tmpl gm_tplpnk24geo6qd8;
extern const uint32_t gm_tplpnk24geo6qd8_i[];
extern const gm_tmpl_piece gm_tplpnk24geo6qd8_p[];
extern const gm_spec *const gm_tplpnk24geo6qd8_s[];
extern const gm_spec *const gm_tplpntqck8i8f5b_s[];
extern const gm_spec *const gm_tplpqhejpqnulcm_s[];
extern const uint32_t gm_tplpqtqehhhq7oj_i[];
extern const uint32_t gm_tplpsmnsqmt7n3e_i[];
extern const gm_tmpl gm_tplptfb9kvaaidf;
extern const uint32_t gm_tplptfb9kvaaidf_i[];
extern const gm_tmpl_piece gm_tplptfb9kvaaidf_p[];
extern const gm_spec *const gm_tplptfb9kvaaidf_s[];
extern const uint32_t gm_tplpv6nab1nov2l_i[];
extern const gm_tmpl gm_tplq0stkp3a31gd;
extern const uint32_t gm_tplq0stkp3a31gd_i[];
extern const gm_tmpl_piece gm_tplq0stkp3a31gd_p[];
extern const gm_spec *const gm_tplq0stkp3a31gd_s[];
extern const gm_tmpl gm_tplq11qqgpg1tv1;
extern const uint32_t gm_tplq11qqgpg1tv1_i[];
extern const gm_tmpl_piece gm_tplq11qqgpg1tv1_p[];
extern const gm_spec *const gm_tplq11qqgpg1tv1_s[];
extern const gm_tmpl_piece gm_tplq22c8v3q90vp_p[];
extern const gm_tmpl_piece gm_tplq2990pmh4vlq_p[];
extern const gm_tmpl_piece gm_tplq75gqr5tvlmd_p[];
extern const gm_tmpl_piece gm_tplq85e99v067d0_p[];
extern const gm_tmpl gm_tplq8t63lu2docj;
extern const uint32_t gm_tplq8t63lu2docj_i[];
extern const gm_tmpl_piece gm_tplq8t63lu2docj_p[];
extern const gm_spec *const gm_tplq8t63lu2docj_s[];
extern const uint32_t gm_tplqbglsd979t5c_i[];
extern const gm_tmpl_piece gm_tplqd2g84l5ne39_p[];
extern const gm_tmpl_piece gm_tplqgt00aqumuje_p[];
extern const gm_tmpl_piece gm_tplqijsf4gm2gj7_p[];
extern const gm_tmpl_piece gm_tplqjo10upi8bs6_p[];
extern const gm_tmpl_piece gm_tplqnml5avaeikk_p[];
extern const gm_spec *const gm_tplqnml5avaeikk_s[];
extern const gm_tmpl gm_tplqnufra7h2p1s;
extern const uint32_t gm_tplqnufra7h2p1s_i[];
extern const gm_tmpl_piece gm_tplqnufra7h2p1s_p[];
extern const gm_spec *const gm_tplqnufra7h2p1s_s[];
extern const gm_spec *const gm_tplqrq50fficqgg_s[];
extern const gm_tmpl gm_tplqstpsk3jkk1c;
extern const uint32_t gm_tplqstpsk3jkk1c_i[];
extern const gm_tmpl_piece gm_tplqstpsk3jkk1c_p[];
extern const gm_spec *const gm_tplqstpsk3jkk1c_s[];
extern const uint32_t gm_tplr0qnbmgpa2m5_i[];
extern const gm_tmpl gm_tplr869c1s382eh;
extern const uint32_t gm_tplr869c1s382eh_i[];
extern const gm_tmpl_piece gm_tplr869c1s382eh_p[];
extern const gm_spec *const gm_tplr869c1s382eh_s[];
extern const gm_spec *const gm_tplr9mrmvfj4528_s[];
extern const uint32_t gm_tplr9ocl0upgsti_i[];
extern const gm_tmpl_piece gm_tplrbicm1oan2em_p[];
extern const gm_spec *const gm_tplrbicm1oan2em_s[];
extern const gm_tmpl_piece gm_tplrcmh11f2ocju_p[];
extern const uint32_t gm_tplrfd6gt4ivckl_i[];
extern const gm_tmpl_piece gm_tplrgc9dqk5ofi0_p[];
extern const gm_tmpl gm_tplrivm1rlf1ps3;
extern const uint32_t gm_tplrivm1rlf1ps3_i[];
extern const gm_tmpl_piece gm_tplrivm1rlf1ps3_p[];
extern const gm_spec *const gm_tplrivm1rlf1ps3_s[];
extern const gm_tmpl_piece gm_tplrlqq48dtu7p5_p[];
extern const gm_tmpl gm_tplrp7ukmgscavj;
extern const uint32_t gm_tplrp7ukmgscavj_i[];
extern const gm_tmpl_piece gm_tplrp7ukmgscavj_p[];
extern const gm_spec *const gm_tplrp7ukmgscavj_s[];
extern const gm_spec *const gm_tplrtd64pk59l9s_s[];
extern const gm_spec *const gm_tplrveq8m992ml7_s[];
extern const gm_tmpl gm_tpls3402qmr7otb;
extern const uint32_t gm_tpls3402qmr7otb_i[];
extern const gm_tmpl_piece gm_tpls3402qmr7otb_p[];
extern const gm_spec *const gm_tpls3402qmr7otb_s[];
extern const gm_spec *const gm_tpls3fe84n8lo7i_s[];
extern const gm_spec *const gm_tpls4d220l28nlk_s[];
extern const gm_tmpl_piece gm_tplsbup40nbd6sp_p[];
extern const gm_spec *const gm_tplsdokr8v76bhc_s[];
extern const gm_spec *const gm_tplsfkokuc5r1td_s[];
extern const gm_tmpl gm_tplsgoark2bt8qs;
extern const uint32_t gm_tplsgoark2bt8qs_i[];
extern const gm_tmpl_piece gm_tplsgoark2bt8qs_p[];
extern const gm_spec *const gm_tplsgoark2bt8qs_s[];
extern const uint32_t gm_tplsjufktgf4o1v_i[];
extern const gm_tmpl gm_tplsl0pki4ptj5n;
extern const uint32_t gm_tplsl0pki4ptj5n_i[];
extern const gm_tmpl_piece gm_tplsl0pki4ptj5n_p[];
extern const gm_spec *const gm_tplsl0pki4ptj5n_s[];
extern const gm_spec *const gm_tplslqhr3ac3ilc_s[];
extern const gm_tmpl gm_tplsm5f7cplsvdp;
extern const uint32_t gm_tplsm5f7cplsvdp_i[];
extern const gm_tmpl_piece gm_tplsm5f7cplsvdp_p[];
extern const gm_spec *const gm_tplsm5f7cplsvdp_s[];
extern const uint32_t gm_tplso3hs27fd4l4_i[];
extern const gm_tmpl_piece gm_tplso413blsqnmm_p[];
extern const uint32_t gm_tplsrms2036pbmr_i[];
extern const uint32_t gm_tplsthb0beh35ts_i[];
extern const gm_spec *const gm_tplsvom444tkjq2_s[];
extern const gm_tmpl gm_tplt1qet9kkgdjv;
extern const uint32_t gm_tplt1qet9kkgdjv_i[];
extern const gm_tmpl_piece gm_tplt1qet9kkgdjv_p[];
extern const gm_spec *const gm_tplt1qet9kkgdjv_s[];
extern const gm_spec *const gm_tplt2babpet96ij_s[];
extern const gm_tmpl gm_tplt5hu85fc8epn;
extern const uint32_t gm_tplt5hu85fc8epn_i[];
extern const gm_tmpl_piece gm_tplt5hu85fc8epn_p[];
extern const gm_spec *const gm_tplt5hu85fc8epn_s[];
extern const gm_spec *const gm_tplt5jbb3iqgb9i_s[];
extern const gm_spec *const gm_tplt71r3qrvms75_s[];
extern const uint32_t gm_tplt7tm5142l0mh_i[];
extern const gm_tmpl_piece gm_tpltb9h1t5060dp_p[];
extern const gm_tmpl gm_tpltbjeg9j1cop1;
extern const uint32_t gm_tpltbjeg9j1cop1_i[];
extern const gm_tmpl_piece gm_tpltbjeg9j1cop1_p[];
extern const gm_spec *const gm_tpltbjeg9j1cop1_s[];
extern const gm_spec *const gm_tpltc341vi3mg7c_s[];
extern const gm_tmpl_piece gm_tpltdbm1hrk9ig9_p[];
extern const gm_spec *const gm_tplteu0ijrjjsvv_s[];
extern const gm_tmpl gm_tpltf48r6d8b3mv;
extern const uint32_t gm_tpltf48r6d8b3mv_i[];
extern const gm_tmpl_piece gm_tpltf48r6d8b3mv_p[];
extern const gm_spec *const gm_tpltf48r6d8b3mv_s[];
extern const gm_spec *const gm_tpltj7umjd53udq_s[];
extern const gm_tmpl gm_tpltm9r5n97je13;
extern const uint32_t gm_tpltm9r5n97je13_i[];
extern const gm_tmpl_piece gm_tpltm9r5n97je13_p[];
extern const gm_spec *const gm_tpltm9r5n97je13_s[];
extern const uint32_t gm_tpltntsi389cfqq_i[];
extern const gm_tmpl_piece gm_tpltpdi9dr9uccc_p[];
extern const gm_tmpl_piece gm_tpltrvmjk8jhmh7_p[];
extern const uint32_t gm_tpltt9gd20e1v7c_i[];
extern const uint32_t gm_tpltvrl7dp7h9m1_i[];
extern const uint32_t gm_tplu0h8mqm004jg_i[];
extern const gm_tmpl_piece gm_tplu272587ugnvi_p[];
extern const gm_tmpl_piece gm_tplu49icuspir05_p[];
extern const gm_tmpl_piece gm_tplu5a7am6918r4_p[];
extern const gm_spec *const gm_tplu5a7am6918r4_s[];
extern const gm_tmpl gm_tplu65jn8nvmavg;
extern const uint32_t gm_tplu65jn8nvmavg_i[];
extern const gm_tmpl_piece gm_tplu65jn8nvmavg_p[];
extern const gm_spec *const gm_tplu65jn8nvmavg_s[];
extern const uint32_t gm_tplu7gkm8brh8s9_i[];
extern const gm_spec *const gm_tplu7oi9kuo0adg_s[];
extern const gm_tmpl gm_tplue01enectvb0;
extern const uint32_t gm_tplue01enectvb0_i[];
extern const gm_tmpl_piece gm_tplue01enectvb0_p[];
extern const gm_spec *const gm_tplue01enectvb0_s[];
extern const uint32_t gm_tplue5m5sk8b446_i[];
extern const gm_spec *const gm_tpluguraohl9kn4_s[];
extern const gm_tmpl gm_tplui184heavke2;
extern const uint32_t gm_tplui184heavke2_i[];
extern const gm_tmpl_piece gm_tplui184heavke2_p[];
extern const gm_spec *const gm_tplui184heavke2_s[];
extern const gm_tmpl_piece gm_tplulq1qidn3nog_p[];
extern const gm_tmpl_piece gm_tplun02iesa1r5k_p[];
extern const gm_tmpl gm_tplupuvr4efpn1v;
extern const uint32_t gm_tplupuvr4efpn1v_i[];
extern const gm_tmpl_piece gm_tplupuvr4efpn1v_p[];
extern const gm_spec *const gm_tplupuvr4efpn1v_s[];
extern const gm_tmpl gm_tplurkkmrij8g4f;
extern const uint32_t gm_tplurkkmrij8g4f_i[];
extern const gm_tmpl_piece gm_tplurkkmrij8g4f_p[];
extern const gm_spec *const gm_tplurkkmrij8g4f_s[];
extern const gm_tmpl gm_tplut5h6m1atjoq;
extern const uint32_t gm_tplut5h6m1atjoq_i[];
extern const gm_tmpl_piece gm_tplut5h6m1atjoq_p[];
extern const gm_spec *const gm_tplut5h6m1atjoq_s[];
extern const gm_tmpl_piece gm_tplutkid6t0497p_p[];
extern const gm_spec *const gm_tpluttgpct24aib_s[];
extern const gm_tmpl gm_tpluuksm24afvp0;
extern const uint32_t gm_tpluuksm24afvp0_i[];
extern const gm_tmpl_piece gm_tpluuksm24afvp0_p[];
extern const gm_spec *const gm_tpluuksm24afvp0_s[];
extern const gm_tmpl_piece gm_tpluvvj643rir9m_p[];
extern const gm_tmpl gm_tplv1cj36rb6m0h;
extern const uint32_t gm_tplv1cj36rb6m0h_i[];
extern const gm_tmpl_piece gm_tplv1cj36rb6m0h_p[];
extern const gm_spec *const gm_tplv1cj36rb6m0h_s[];
extern const gm_spec *const gm_tplv3tv8ufguj7s_s[];
extern const gm_tmpl_piece gm_tplv8uh6lopnmo9_p[];
extern const uint32_t gm_tplvbcfr0k6nmhv_i[];
extern const gm_tmpl_piece gm_tplvdkp4jmav7jr_p[];
extern const gm_spec *const gm_tplver5rcnpckae_s[];
extern const gm_tmpl gm_tplvlqrdo11rh5u;
extern const uint32_t gm_tplvlqrdo11rh5u_i[];
extern const gm_tmpl_piece gm_tplvlqrdo11rh5u_p[];
extern const gm_spec *const gm_tplvlqrdo11rh5u_s[];
extern const gm_spec *const gm_tplvoc1m9eei9ar_s[];
extern const gm_tmpl_piece gm_tplvp8cbldhvmbl_p[];
extern const uint32_t gm_tplvpehcchgo971_i[];
extern const gm_tmpl gm_tplvqfop4uu1u5q;
extern const uint32_t gm_tplvqfop4uu1u5q_i[];
extern const gm_tmpl_piece gm_tplvqfop4uu1u5q_p[];
extern const gm_spec *const gm_tplvqfop4uu1u5q_s[];
extern const gm_tmpl_piece gm_tplvvra4j0j9pnt_p[];
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_align_offset_6351vnc(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_align_offset_6351vnc F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* align */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    {
        uint64_t t2 = gm_l1;
        uint8_t t3 = (!(t2 == ((uint64_t)0ULL)));
        if (t3) {
            uint64_t t4 = gm_l1;
            uint64_t t5 = gm_l1;
            uint64_t x8 = t5;
            uint64_t r6 = (uint64_t)(x8 - ((uint64_t)1ULL)); bool o7 = r6 > x8;
            if (o7) gm_trap("integer overflow in `-`", gm_srcc24pnihhgkug, 431, 40);
            uint64_t t9 = r6;
            uint64_t t10 = (uint64_t)(t4 & t9);
            uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
            gm_l2 = t11;
        } else {
            gm_l2 = ((uint8_t)0);
        }
        uint8_t t12 = gm_l2;
        if (t12) {
        } else {
            gm_b16_8 t13;
            GM_ST(void *, (uint8_t *)&t13, (void *)(gm_str5hsguai1r7));
            GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(33));
            { gm_buf mb = {0}; size_t ml = GM_LD(uintptr_t, ((uint8_t *)&t13) + 8); const uint8_t *mp = GM_LD(void *, ((uint8_t *)&t13)); if (ml == 16 && memcmp(mp, "assertion failed", 16) == 0) gm_buf_push(&mb, mp, ml); else { gm_buf_push(&mb, "assertion failed: ", 18); gm_buf_push(&mb, mp, ml); } gm_trap_bytes(mb.data, mb.len, gm_srcc24pnihhgkug, 431, 5); }
        }
    }
    void * t14 = gm_l0;
    uint64_t t15 = (uintptr_t)t14;
    uint64_t t16 = (uint64_t)((uint64_t)((uint64_t)0ULL) - (uint64_t)t15);
    uint64_t t17 = gm_l1;
    uint64_t x20 = t17;
    uint64_t r18 = (uint64_t)(x20 - ((uint64_t)1ULL)); bool o19 = r18 > x20;
    if (o19) gm_trap("integer overflow in `-`", gm_srcc24pnihhgkug, 432, 24);
    uint64_t t21 = r18;
    uint64_t t22 = (uint64_t)(t16 & t21);
    F.ret = t22;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_arena_alloc_g7r00vv(void * a0, uint64_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_arena_alloc_g7r00vv F;
    void * gm_l0; /* data */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t gm_l3;
    void * t2 = gm_l0;
    if ((uintptr_t)t2 % 8 != 0) gm_trap_misaligned((uintptr_t)t2, 8, gm_srcip69en21ht7v, 89, 17);
    void * t3 = t2;
    uint64_t t4 = gm_l1;
    gm_t9qkh0rsooc8d t5 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cb1eaa43mol));
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&t5) + 0));
    uint8_t t7 = (uint8_t)((t6 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t8;
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)2ULL));
    if (t7) {
        uint64_t t9 = gm_l2;
        uint64_t t10 = (t9 > ((uint64_t)8ULL) ? t9 : ((uint64_t)8ULL));
        gm_l3 = t10;
    } else {
        uint64_t t11 = gm_l2;
        gm_l3 = t11;
    }
    uint64_t t12 = gm_l3;
    void * t13 = gm_f_chunk_alloc_1eqlbf2(t3, t4, t12);
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_arena_resize_844cj01(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_arena_resize_844cj01 F;
    void * gm_l0; /* data */
    void * gm_l1; /* p */
    uint64_t gm_l2; /* old */
    uint64_t gm_l3; /* new */
    uint64_t gm_l4; /* align */
    void * gm_l5; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 99u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    if ((uintptr_t)t2 % 8 != 0) gm_trap_misaligned((uintptr_t)t2, 8, gm_srcip69en21ht7v, 132, 10);
    void * t3 = t2;
    gm_l5 = t3;
    void * t4 = gm_l5;
    void * t5 = gm_l1;
    uint64_t t6 = gm_l2;
    uint64_t t7 = gm_l3;
    uint8_t t8 = gm_f_chunk_resize_cg5k3mt(t4, t5, t6, t7);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_chunk_alloc_1eqlbf2(void * a0, uint64_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_chunk_alloc_1eqlbf2 F;
    void * gm_l0; /* a */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    void * gm_l3; /* c */
    uint64_t gm_l4; /* mask */
    uint64_t gm_l5; /* start */
    GM_STACK_CHECK(&F, 532u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l6;
    gm_b16_8 gm_l7;
    {
        {
            void * t6 = gm_l0;
            uint8_t t7 = (uint8_t)(GM_LD(void *, (((uint8_t *)t6) + 16)) != 0);
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = GM_LD(void *, (((uint8_t *)t6) + 16));
            gm_l3 = t8;
            uint64_t t9 = gm_l2;
            uint64_t t10 = (uint64_t)((uint64_t)t9 - (uint64_t)((uint64_t)1ULL));
            gm_l4 = t10;
            uint64_t t11 = gm_l2;
            uint8_t t12 = (t11 <= ((uint64_t)16ULL));
            if (t12) {
                void * t13 = gm_l0;
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 32));
                uint64_t t15 = gm_l4;
                uint64_t t16 = (uint64_t)((uint64_t)t14 + (uint64_t)t15);
                uint64_t t17 = gm_l4;
                uint64_t t18 = (uint64_t)~t17;
                uint64_t t19 = (uint64_t)(t16 & t18);
                gm_l5 = t19;
            } else {
                void * t20 = gm_l0;
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 32));
                void * t22 = gm_l3;
                void * t23 = gm_l0;
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t23) + 32));
                void * t25 = gm_l0;
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 32));
                uint64_t t27 = ((uintptr_t)t26) - (uintptr_t)t24;
                gm_b16_8 t28;
                GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t22 + (uintptr_t)t24 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
                gm_l6 = t28;
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t30 = gm_l2;
                uint64_t t31 = gm_f_align_offset_6351vnc(t29, t30);
                uint64_t t32 = (uint64_t)((uint64_t)t21 + (uint64_t)t31);
                gm_l5 = t32;
            }
            {
                {
                    uint64_t t33 = gm_l5;
                    void * t34 = gm_l0;
                    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)t34) + 24));
                    uint8_t t36 = (t33 <= t35);
                    if (!t36) {
                        goto gm_lb4;
                    }
                    uint64_t t37 = gm_l1;
                    void * t38 = gm_l0;
                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 24));
                    uint64_t t40 = gm_l5;
                    uint64_t t41 = (uint64_t)((uint64_t)t39 - (uint64_t)t40);
                    uint8_t t42 = (t37 <= t41);
                    if (!t42) {
                        goto gm_lb4;
                    }
                    void * t43 = gm_l0;
                    uint64_t t44 = gm_l5;
                    GM_ST(uint64_t, (((uint8_t *)t43) + 40), t44);
                    void * t45 = gm_l0;
                    uint64_t t46 = gm_l5;
                    uint64_t t47 = gm_l1;
                    uint64_t t48 = (uint64_t)((uint64_t)t46 + (uint64_t)t47);
                    GM_ST(uint64_t, (((uint8_t *)t45) + 32), t48);
                    void * t49 = gm_l3;
                    uint64_t t50 = gm_l5;
                    void * t51 = gm_l0;
                    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)t51) + 24));
                    uint64_t t53 = ((uintptr_t)t52) - (uintptr_t)t50;
                    gm_b16_8 t54;
                    GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t49 + (uintptr_t)t50 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
                    gm_l7 = t54;
                    void * t55 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t56 = gm_l1;
                    void * t57 = t55;
                    F.ret = t57;
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t58 = gm_l0;
    uint64_t t59 = gm_l1;
    uint64_t t60 = gm_l2;
    void * t61 = gm_f_new_chunk_alloc_rejccuh(t58, t59, t60);
    F.ret = t61;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dir_of_ho73hue(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_dir_of_ho73hue F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_th2lqbo77pvsc gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_f_parent_lk0iero((void *)&gm_l2, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
        gm_l1 = t4;
    } else {
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(0));
        gm_l1 = t5;
    }
    gm_b16_8 t6 = gm_l1;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_2n758ft(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_for_body_2n758ft F;
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        {
            memmove(((uint8_t *)&F.l1), ((uint8_t *)&F.l0), 56);
            gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
            gm_b16_8 t5 = gm_f_dir_of_ho73hue((void *)NULL, cx, NULL, t4);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_did_close_f9lpcgi *)((&F.h)->up))->l5));
            uint8_t t7 = (gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
            if (t7) {
                gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = 0;
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfpg6jsb3cfp6, 297, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_545055n(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_for_body_545055n F;
    gm_tpe1hv3fekn05 gm_l0; /* <item> */
    gm_tpe1hv3fekn05 gm_l1; /* kv */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    memcpy(&gm_l0, a0, sizeof gm_l0);
    {
        {
            memmove(((uint8_t *)&gm_l1), ((uint8_t *)&gm_l0), 24);
            void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_watched_files_changed_qvnrc63 *)((&F.h)->up))->l0));
            void * t5 = (void *)(((uint8_t *)t4) + 120);
            gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
            gm_b0_1 t7 = gm_f_put_5c6qgui((void *)NULL, cx, NULL, t5, t6, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfpg6jsb3cfp6, 369, 9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_uffukrf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_uffukrf F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_check_link_chains_sttldqn *)((&F.h)->up))->l6);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 291, 9);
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
inline __attribute__((aligned(4))) uint8_t gm_f_track_resize_3vjj8df(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_track_resize_3vjj8df F;
    void * gm_l0; /* data */
    void * gm_l1; /* p */
    uint64_t gm_l2; /* old */
    uint64_t gm_l3; /* new */
    uint64_t gm_l4; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 42u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
const char gm_src4nj79mj9jk57[] = "compiler/sema/soa.gm";
const char gm_src7hmnlrtmirgt[] = "compiler/cgen/vector.gm";
const char gm_src8m8lg034q48k[] = "compiler/parse/lits.gm";
const char gm_srcam3eta7u4mec[] = "compiler/lir/lower_pat.gm";
const char gm_srccujoh2vgr9aq[] = "compiler/lir/lower.gm";
const char gm_srce5lfiiur8udn[] = "compiler/cgen/debug.gm";
const char gm_srch12rfrebvus5[] = "compiler/interp/word.gm";
const char gm_srchb3q445ql7i6[] = "compiler/driver/notes.gm";
const char gm_srcintcpduj3u2g[] = "lib/std/hash/sha256/sha256.gm";
const char gm_srcip69en21ht7v[] = "lib/std/arena/arena.gm";
const char gm_srcn623bb2dv5no[] = "compiler/driver/flags.gm";
const char gm_srcngug8co99ok1[] = "compiler/check/methods.gm";
const char gm_srcoa5tg48qb85s[] = "compiler/cgen/lirc.gm";
const char gm_srcochlrb3nk64u[] = "compiler/cgen/layout.gm";
const char gm_srcp0l171g2m7ho[] = "compiler/interp/fiber.gm";
const char gm_srcslgepk183b7r[] = "lib/std/text/text.gm";
const gm_c0hpp5iblvv_t gm_c0hpp5iblvv[1] __attribute__((aligned(8))) = {{(const void *)(gm_cbqocsf2pnm), {107,0,0,0,0,0,0,0}}};
const gm_c2tkt0obrcs_t gm_c2tkt0obrcs[1] __attribute__((aligned(8))) = {{(const void *)(gm_ck2frdf39i7), {5,0,0,0,0,0,0,0}}};
const gm_c8g6p8jp14b_t gm_c8g6p8jp14b[1] __attribute__((aligned(8))) = {{(const void *)(gm_css0is294pa), {5,0,0,0,0,0,0,0}, (const void *)(gm_cgsatlrqc4j), {3,0,0,0,0,0,0,0}, (const void *)(gm_crr0lcslqi7), {7,0,0,0,0,0,0,0}, (const void *)(gm_c2gnvqjl56t), {4,0,0,0,0,0,0,0}, (const void *)(gm_c4tkno4ihu4), {3,0,0,0,0,0,0,0}, (const void *)(gm_c741neqb2fg), {3,0,0,0,0,0,0,0}}};
const gm_cf807b860br_t gm_cf807b860br[1] __attribute__((aligned(8))) = {{(const void *)((void *)gm_f_track_alloc_ef9b553), (const void *)((void *)gm_f_track_resize_3vjj8df), (const void *)((void *)gm_f_track_free_n3n5osq), {0,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_5_t gm_cgsmfcq937e_5[1] __attribute__((aligned(8))) = {{(const void *)(gm_c1ud45er2tv), {0,0,0,0,0,0,0,0}}};
const gm_cjfp4khah06_t gm_cjfp4khah06[1] __attribute__((aligned(8))) = {{(const void *)(gm_cv5npqnefda), {6,0,0,0,0,0,0,0}, (const void *)(gm_cen8idnq6iv), {6,0,0,0,0,0,0,0}, (const void *)(gm_c0ocv2md26k), {9,0,0,0,0,0,0,0}, (const void *)(gm_c9j710of7ks), {5,0,0,0,0,0,0,0}, (const void *)(gm_cgnn9n3q0cc), {4,0,0,0,0,0,0,0}}};
const gm_cjlj93gp0or_t gm_cjlj93gp0or[1] __attribute__((aligned(8))) = {{(const void *)((void *)gm_f_arena_alloc_g7r00vv), (const void *)((void *)gm_f_arena_resize_844cj01), (const void *)((void *)gm_f_arena_free_sue7vih), {0,0,0,0,0,0,0,0}}};
const gm_cuqbj62gqhf_3_t gm_cuqbj62gqhf_3[1] __attribute__((aligned(8))) = {{(const void *)(gm_cj4ge4vvlni), {5,0,0,0,0,0,0,0}}};
const gm_k26087qrbis_t gm_k26087qrbis[1] __attribute__((aligned(8))) = {{(const void *)(gm_s8m8lg034q48k), {22,0,0,0,0,0,0,0,128,1,0,0,27,0,0,0}, (const void *)(gm_sf95vtk76dt5j), {20,0,0,0,0,0,0,0}}};
const gm_k31gq95hnt3_t gm_k31gq95hnt3[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp0l171g2m7ho), {24,0,0,0,0,0,0,0,54,1,0,0,46,0,0,0}, (const void *)(gm_s9sfk4cm0i8u4), {7,0,0,0,0,0,0,0}}};
const gm_k34snah9fs3_t gm_k34snah9fs3[1] __attribute__((aligned(8))) = {{(const void *)(gm_s0dtioet3p4f6), {22,0,0,0,0,0,0,0,194,3,0,0,16,0,0,0}, (const void *)(gm_s4l8gsliehera), {16,0,0,0,0,0,0,0}}};
const gm_k3907eio7g4_t gm_k3907eio7g4[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,36,2,0,0,25,0,0,0}, (const void *)(gm_s6m88j5u3flig), {5,0,0,0,0,0,0,0}}};
const gm_k400b8lkki5_t gm_k400b8lkki5[1] __attribute__((aligned(8))) = {{(const void *)(gm_s3dhhc4laniae), {21,0,0,0,0,0,0,0,34,2,0,0,17,0,0,0}, (const void *)(gm_s6fmmm148r6o3), {11,0,0,0,0,0,0,0}}};
const gm_k5emj9gp7c2_t gm_k5emj9gp7c2[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,42,1,0,0,56,0,0,0}, (const void *)(gm_srucsf9466hv7), {4,0,0,0,0,0,0,0}}};
const gm_k66sf6gvqqo_t gm_k66sf6gvqqo[1] __attribute__((aligned(8))) = {{(const void *)(gm_s2u46tincrqmv), {24,0,0,0,0,0,0,0,73,0,0,0,16,0,0,0}, (const void *)(gm_s797e8kr2a9qh), {13,0,0,0,0,0,0,0}}};
const gm_kgva4o2upll_t gm_kgva4o2upll[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,3,1,0,0,37,0,0,0}, (const void *)(gm_srucsf9466hv7), {4,0,0,0,0,0,0,0}}};
const gm_kh0l7tmcc0l_t gm_kh0l7tmcc0l[1] __attribute__((aligned(8))) = {{(const void *)(gm_st8vis9r8b4d9), {30,0,0,0,0,0,0,0,171,0,0,0,73,0,0,0}, (const void *)(gm_s8om3gihgkru8), {7,0,0,0,0,0,0,0}}};
const gm_kh1ssdqq46n_t gm_kh1ssdqq46n[1] __attribute__((aligned(8))) = {{(const void *)(gm_s3s76fqo1a9jk), {23,0,0,0,0,0,0,0,56,0,0,0,12,0,0,0}, (const void *)(gm_sk0g3po7mv29v), {11,0,0,0,0,0,0,0}}};
const gm_khn8fent65f_t gm_khn8fent65f[1] __attribute__((aligned(8))) = {{(const void *)(gm_sqp133sovb148), {24,0,0,0,0,0,0,0,42,0,0,0,14,0,0,0}, (const void *)(gm_sgc0gatbmtea3), {12,0,0,0,0,0,0,0}}};
const gm_klmin0lakrd_t gm_klmin0lakrd[1] __attribute__((aligned(8))) = {{(const void *)(gm_s8m8lg034q48k), {22,0,0,0,0,0,0,0,50,0,0,0,23,0,0,0}, (const void *)(gm_scon5d5hl81e6), {16,0,0,0,0,0,0,0}}};
const gm_kpagkukn244_t gm_kpagkukn244[1] __attribute__((aligned(8))) = {{(const void *)(gm_s786i8duem00q), {26,0,0,0,0,0,0,0,74,1,0,0,57,0,0,0}, (const void *)(gm_sg9102k54psou), {15,0,0,0,0,0,0,0}}};
const gm_kqfbmlr3820_t gm_kqfbmlr3820[1] __attribute__((aligned(8))) = {{(const void *)(gm_s2u46tincrqmv), {24,0,0,0,0,0,0,0,89,0,0,0,11,0,0,0}, (const void *)(gm_scvsibgrrt3sc), {12,0,0,0,0,0,0,0}}};
const gm_kqn03v7t2qt_t gm_kqn03v7t2qt[1] __attribute__((aligned(8))) = {{(const void *)(gm_sdjp1iiokf034), {24,0,0,0,0,0,0,0,3,1,0,0,30,0,0,0}, (const void *)(gm_svrv9jmovu8v4), {19,0,0,0,0,0,0,0}}};
const gm_krt0ppukvqv_t gm_krt0ppukvqv[1] __attribute__((aligned(8))) = {{(const void *)(gm_sr4magk9naq4q), {22,0,0,0,0,0,0,0,238,0,0,0,53,0,0,0}, (const void *)(gm_spki3o9t7n682), {3,0,0,0,0,0,0,0}}};
const gm_ks22s8eoua6_t gm_ks22s8eoua6[1] __attribute__((aligned(8))) = {{(const void *)(gm_s3d0v42kavhv7), {18,0,0,0,0,0,0,0,152,1,0,0,12,0,0,0}, (const void *)(gm_scffrkp2h220o), {4,0,0,0,0,0,0,0}}};
const gm_kt5h0kaajkp_t gm_kt5h0kaajkp[1] __attribute__((aligned(8))) = {{(const void *)(gm_sstmd1b5da98l), {24,0,0,0,0,0,0,0,245,0,0,0,29,0,0,0}, (const void *)(gm_see48nut40kq2), {12,0,0,0,0,0,0,0}}};
const gm_kukq3ep6ok2_t gm_kukq3ep6ok2[1] __attribute__((aligned(8))) = {{(const void *)(gm_soimgd0jo62fr), {27,0,0,0,0,0,0,0,62,1,0,0,83,0,0,0}, (const void *)(gm_srnn7fn5ngpbk), {16,0,0,0,0,0,0,0}}};
const gm_kv7ioi2ch31_t gm_kv7ioi2ch31[1] __attribute__((aligned(8))) = {{(const void *)(gm_smkeks49vtheo), {30,0,0,0,0,0,0,0,172,0,0,0,29,0,0,0}, (const void *)(gm_sear9h0hhleaj), {5,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl01fkj9ukhaa3_s[] = {NULL};
const gm_spec *const gm_tpl0fdke0kkivcj_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0v0dinrpdv6d_s[] = {NULL};
const gm_spec *const gm_tpl10tenob4hk5k_s[] = {NULL, NULL};
const gm_spec *const gm_tpl11g5872m2bht_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl1rl5q0rqbd7p_s[] = {&(gm_spec){32, 0, 0, 0, 0, 0, 0u, 3}};
const gm_spec *const gm_tpl21lvst2ss96k_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl23mh8eh9cef6_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl24akea6083ka_s[] = {NULL};
const gm_spec *const gm_tpl2g2o9ile1980_s[] = {NULL, NULL};
const gm_spec *const gm_tpl3l3u367o9nte_s[] = {NULL};
const gm_spec *const gm_tpl3mqfas2fo4ue_s[] = {NULL, NULL};
const gm_spec *const gm_tpl48fg75b976dc_s[] = {NULL};
const gm_spec *const gm_tpl4id1qqro5ieq_s[] = {NULL};
const gm_spec *const gm_tpl4mhnbmvg0r80_s[] = {NULL};
const gm_spec *const gm_tpl4mruu7fp92bn_s[] = {NULL, NULL};
const gm_spec *const gm_tpl4s6jv60d1ova_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl4vjhulqo9e1j_s[] = {NULL};
const gm_spec *const gm_tpl60i3afd6fgrq_s[] = {NULL};
const gm_spec *const gm_tpl6f612gert49l_s[] = {NULL};
const gm_spec *const gm_tpl73dfrd33duqe_s[] = {NULL};
const gm_spec *const gm_tpl7eeir95ujdvn_s[] = {NULL};
const gm_spec *const gm_tpl7pm1mtuteh6j_s[] = {NULL};
const gm_spec *const gm_tpl7umtk166uvmr_s[] = {NULL};
const gm_spec *const gm_tpl84h7350ko1q9_s[] = {NULL};
const gm_spec *const gm_tpl97n87h3pcva1_s[] = {NULL};
const gm_spec *const gm_tpl9aq9a9o4f6b1_s[] = {NULL};
const gm_spec *const gm_tpl9jjhckj7f3cl_s[] = {NULL};
const gm_spec *const gm_tpl9red218f96cc_s[] = {NULL};
const gm_spec *const gm_tpl9v8qcr7jilen_s[] = {NULL, NULL};
const gm_spec *const gm_tpla0dc0a9b9i8b_s[] = {NULL};
const gm_spec *const gm_tpla0ldfomuin4r_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplbahlus43pmvm_s[] = {NULL, NULL};
const gm_spec *const gm_tplbnm8984s77af_s[] = {NULL};
const gm_spec *const gm_tplbntf5vbeo67s_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplc47d0vivqs48_s[] = {NULL};
const gm_spec *const gm_tplcein5d5pq2cs_s[] = {NULL, NULL};
const gm_spec *const gm_tplck4jpb6nd99p_s[] = {NULL};
const gm_spec *const gm_tplcnvlhj00qs0h_s[] = {NULL};
const gm_spec *const gm_tpld47p9te8ar36_s[] = {NULL};
const gm_spec *const gm_tpld7ebjjnpmsr0_s[] = {NULL};
const gm_spec *const gm_tpldi9jj8a80irn_s[] = {NULL};
const gm_spec *const gm_tpldmf341p6a4v3_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpldnca4vvdfaim_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tple7ipevcaonst_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tple87ca4est7gh_s[] = {NULL};
const gm_spec *const gm_tplejlojqust5va_s[] = {NULL, NULL};
const gm_spec *const gm_tpleonu21sc9fi7_s[] = {NULL, NULL};
const gm_spec *const gm_tplf6770ieb5fa8_s[] = {NULL};
const gm_spec *const gm_tplfc5euhhi8t98_s[] = {NULL};
const gm_spec *const gm_tplfc7pk3lpk6ih_s[] = {NULL, NULL};
const gm_spec *const gm_tplfl8u4bjhlh1k_s[] = {NULL};
const gm_spec *const gm_tplg05c24rh8peq_s[] = {NULL};
const gm_spec *const gm_tplg7bh9jeid72i_s[] = {NULL};
const gm_spec *const gm_tplg9fiebfrg07k_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplgp08d1iih1si_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplgs2l60s65hm3_s[] = {NULL};
const gm_spec *const gm_tplh44tsrebev3j_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplh8soes50a6ps_s[] = {NULL, NULL};
const gm_spec *const gm_tplhciekfbsqng7_s[] = {NULL};
const gm_spec *const gm_tplhfdokrq767sh_s[] = {NULL};
const gm_spec *const gm_tplicmhpq9e6sbc_s[] = {NULL, NULL};
const gm_spec *const gm_tplijibrlknrr0j_s[] = {NULL};
const gm_spec *const gm_tplip1v4sd2477s_s[] = {NULL};
const gm_spec *const gm_tplj6ss1j7sgouf_s[] = {NULL};
const gm_spec *const gm_tplj92mk62u70db_s[] = {NULL};
const gm_spec *const gm_tplj9vh1qm5m031_s[] = {NULL};
const gm_spec *const gm_tpljd9codq72bc9_s[] = {NULL};
const gm_spec *const gm_tpljv32on6ui3vn_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplk1botso018is_s[] = {NULL};
const gm_spec *const gm_tplk5t5jhqqvnff_s[] = {NULL};
const gm_spec *const gm_tplkh4k0ikfsmp6_s[] = {NULL};
const gm_spec *const gm_tpllf7nufk7lvkm_s[] = {NULL, NULL};
const gm_spec *const gm_tpllm39516ci1mu_s[] = {NULL};
const gm_spec *const gm_tpllni7ogbav7ln_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplmh3jfplam66u_s[] = {NULL, NULL};
const gm_spec *const gm_tplmj3d4h2pi7q3_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplmqflu0tp0eas_s[] = {NULL};
const gm_spec *const gm_tpln8ual3f7nvfq_s[] = {NULL};
const gm_spec *const gm_tplncqge1lihp58_s[] = {NULL, NULL};
const gm_spec *const gm_tplneoolql7n1n7_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplnl7d4k0qgogq_s[] = {NULL};
const gm_spec *const gm_tplo38nq02vgfo5_s[] = {NULL};
const gm_spec *const gm_tplo4mr4l55q97r_s[] = {NULL, NULL};
const gm_spec *const gm_tplodl7i2apj0bs_s[] = {NULL};
const gm_spec *const gm_tplolnkad3lslng_s[] = {NULL};
const gm_spec *const gm_tplomrgvu31uqof_s[] = {NULL};
const gm_spec *const gm_tplp5mnidu5m01d_s[] = {NULL};
const gm_spec *const gm_tplp72dgv8cvduk_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplp81h2rbu9gd2_s[] = {NULL};
const gm_spec *const gm_tplp93m8c6u3nrp_s[] = {NULL, NULL};
const gm_spec *const gm_tplpcjaq35mrruk_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplpehi2hdi7j7m_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplpf7ckn15kjth_s[] = {NULL};
const gm_spec *const gm_tplpntqck8i8f5b_s[] = {NULL};
const gm_spec *const gm_tplpqhejpqnulcm_s[] = {NULL};
const gm_spec *const gm_tplq8t63lu2docj_s[] = {NULL};
const gm_spec *const gm_tplqnml5avaeikk_s[] = {NULL};
const gm_spec *const gm_tplqrq50fficqgg_s[] = {NULL, NULL};
const gm_spec *const gm_tplr9mrmvfj4528_s[] = {NULL};
const gm_spec *const gm_tplrbicm1oan2em_s[] = {NULL};
const gm_spec *const gm_tplrtd64pk59l9s_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplrveq8m992ml7_s[] = {NULL, NULL};
const gm_spec *const gm_tpls3fe84n8lo7i_s[] = {NULL, NULL};
const gm_spec *const gm_tpls4d220l28nlk_s[] = {NULL};
const gm_spec *const gm_tplsdokr8v76bhc_s[] = {&(gm_spec){32, 0, 0, 0, 0, 0, 0u, 3}};
const gm_spec *const gm_tplsfkokuc5r1td_s[] = {NULL};
const gm_spec *const gm_tplslqhr3ac3ilc_s[] = {NULL};
const gm_spec *const gm_tplsvom444tkjq2_s[] = {NULL, NULL};
const gm_spec *const gm_tplt2babpet96ij_s[] = {NULL};
const gm_spec *const gm_tplt5jbb3iqgb9i_s[] = {NULL, NULL};
const gm_spec *const gm_tplt71r3qrvms75_s[] = {NULL, NULL};
const gm_spec *const gm_tpltc341vi3mg7c_s[] = {NULL};
const gm_spec *const gm_tplteu0ijrjjsvv_s[] = {NULL};
const gm_spec *const gm_tpltj7umjd53udq_s[] = {NULL};
const gm_spec *const gm_tpltm9r5n97je13_s[] = {NULL};
const gm_spec *const gm_tplu5a7am6918r4_s[] = {NULL};
const gm_spec *const gm_tplu7oi9kuo0adg_s[] = {NULL};
const gm_spec *const gm_tpluguraohl9kn4_s[] = {NULL, NULL};
const gm_spec *const gm_tpluttgpct24aib_s[] = {NULL};
const gm_spec *const gm_tplv3tv8ufguj7s_s[] = {NULL, NULL};
const gm_spec *const gm_tplver5rcnpckae_s[] = {NULL};
const gm_spec *const gm_tplvoc1m9eei9ar_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplvqfop4uu1u5q_s[] = {NULL, NULL};
const gm_tmpl gm_tpl00b67aeoiuop = {3u, gm_tpl00b67aeoiuop_p, gm_tpl00b67aeoiuop_i, gm_tpl00b67aeoiuop_s};
const gm_tmpl gm_tpl00nmcu166crh = {1u, gm_tpl00nmcu166crh_p, gm_tpl00nmcu166crh_i, gm_tpl00nmcu166crh_s};
const gm_tmpl gm_tpl07mnbdjjl9l9 = {2u, gm_tpl07mnbdjjl9l9_p, gm_tpl07mnbdjjl9l9_i, gm_tpl07mnbdjjl9l9_s};
const gm_tmpl gm_tpl0f11vet24cfp = {1u, gm_tpl0f11vet24cfp_p, gm_tpl0f11vet24cfp_i, gm_tpl0f11vet24cfp_s};
const gm_tmpl gm_tpl0nkr24e0pbov = {1u, gm_tpl0nkr24e0pbov_p, gm_tpl0nkr24e0pbov_i, gm_tpl0nkr24e0pbov_s};
const gm_tmpl gm_tpl0qht8d5me9ih = {4u, gm_tpl0qht8d5me9ih_p, gm_tpl0qht8d5me9ih_i, gm_tpl0qht8d5me9ih_s};
const gm_tmpl gm_tpl0qtvff8tbmrk = {1u, gm_tpl0qtvff8tbmrk_p, gm_tpl0qtvff8tbmrk_i, gm_tpl0qtvff8tbmrk_s};
const gm_tmpl gm_tpl16elqfq3d1nr = {5u, gm_tpl16elqfq3d1nr_p, gm_tpl16elqfq3d1nr_i, gm_tpl16elqfq3d1nr_s};
const gm_tmpl gm_tpl1kmako3cfauf = {1u, gm_tpl1kmako3cfauf_p, gm_tpl1kmako3cfauf_i, gm_tpl1kmako3cfauf_s};
const gm_tmpl gm_tpl1lvejpvpq0qh = {2u, gm_tpl1lvejpvpq0qh_p, gm_tpl1lvejpvpq0qh_i, gm_tpl1lvejpvpq0qh_s};
const gm_tmpl gm_tpl1m8i6hjdkujp = {2u, gm_tpl1m8i6hjdkujp_p, gm_tpl1m8i6hjdkujp_i, gm_tpl1m8i6hjdkujp_s};
const gm_tmpl gm_tpl1okik3clcoee = {5u, gm_tpl1okik3clcoee_p, gm_tpl1okik3clcoee_i, gm_tpl1okik3clcoee_s};
const gm_tmpl gm_tpl1rdf0mm7rjgv = {3u, gm_tpl1rdf0mm7rjgv_p, gm_tpl1rdf0mm7rjgv_i, gm_tpl1rdf0mm7rjgv_s};
const gm_tmpl gm_tpl2dia2gbnfh9l = {1u, gm_tpl2dia2gbnfh9l_p, gm_tpl2dia2gbnfh9l_i, gm_tpl2dia2gbnfh9l_s};
const gm_tmpl gm_tpl2egb012obd94 = {1u, gm_tpl2egb012obd94_p, gm_tpl2egb012obd94_i, gm_tpl2egb012obd94_s};
const gm_tmpl gm_tpl2fb8qlpeqlet = {2u, gm_tpl2fb8qlpeqlet_p, gm_tpl2fb8qlpeqlet_i, gm_tpl2fb8qlpeqlet_s};
const gm_tmpl gm_tpl2g2o9ile1980 = {2u, gm_tpl2g2o9ile1980_p, gm_tpl2g2o9ile1980_i, gm_tpl2g2o9ile1980_s};
const gm_tmpl gm_tpl2qal2i0dmdum = {1u, gm_tpl2qal2i0dmdum_p, gm_tpl2qal2i0dmdum_i, gm_tpl2qal2i0dmdum_s};
const gm_tmpl gm_tpl2s7fpgand9gc = {1u, gm_tpl2s7fpgand9gc_p, gm_tpl2s7fpgand9gc_i, gm_tpl2s7fpgand9gc_s};
const gm_tmpl gm_tpl3072uo9s1dtn = {3u, gm_tpl3072uo9s1dtn_p, gm_tpl3072uo9s1dtn_i, gm_tpl3072uo9s1dtn_s};
const gm_tmpl gm_tpl30bsqpfobjg8 = {1u, gm_tpl30bsqpfobjg8_p, gm_tpl30bsqpfobjg8_i, gm_tpl30bsqpfobjg8_s};
const gm_tmpl gm_tpl31lgghh3mal3 = {4u, gm_tpl31lgghh3mal3_p, gm_tpl31lgghh3mal3_i, gm_tpl31lgghh3mal3_s};
const gm_tmpl gm_tpl335dut97l9dl = {4u, gm_tpl335dut97l9dl_p, gm_tpl335dut97l9dl_i, gm_tpl335dut97l9dl_s};
const gm_tmpl gm_tpl37uc86rluksa = {1u, gm_tpl37uc86rluksa_p, gm_tpl37uc86rluksa_i, gm_tpl37uc86rluksa_s};
const gm_tmpl gm_tpl3kt8q9c3ih5v = {3u, gm_tpl3kt8q9c3ih5v_p, gm_tpl3kt8q9c3ih5v_i, gm_tpl3kt8q9c3ih5v_s};
const gm_tmpl gm_tpl3svm07kenben = {4u, gm_tpl3svm07kenben_p, gm_tpl3svm07kenben_i, gm_tpl3svm07kenben_s};
const gm_tmpl gm_tpl3tcah2c39gjk = {1u, gm_tpl3tcah2c39gjk_p, gm_tpl3tcah2c39gjk_i, gm_tpl3tcah2c39gjk_s};
const gm_tmpl gm_tpl48fg75b976dc = {1u, gm_tpl48fg75b976dc_p, gm_tpl48fg75b976dc_i, gm_tpl48fg75b976dc_s};
const gm_tmpl gm_tpl4bpbmadpmu1i = {3u, gm_tpl4bpbmadpmu1i_p, gm_tpl4bpbmadpmu1i_i, gm_tpl4bpbmadpmu1i_s};
const gm_tmpl gm_tpl4sdckuvlf4dl = {1u, gm_tpl4sdckuvlf4dl_p, gm_tpl4sdckuvlf4dl_i, gm_tpl4sdckuvlf4dl_s};
const gm_tmpl gm_tpl56mvlv70ecs8 = {1u, gm_tpl56mvlv70ecs8_p, gm_tpl56mvlv70ecs8_i, gm_tpl56mvlv70ecs8_s};
const gm_tmpl gm_tpl5d3ksa1ntdkn = {3u, gm_tpl5d3ksa1ntdkn_p, gm_tpl5d3ksa1ntdkn_i, gm_tpl5d3ksa1ntdkn_s};
const gm_tmpl gm_tpl5qkek6smv4rg = {1u, gm_tpl5qkek6smv4rg_p, gm_tpl5qkek6smv4rg_i, gm_tpl5qkek6smv4rg_s};
const gm_tmpl gm_tpl63djfct0mcad = {1u, gm_tpl63djfct0mcad_p, gm_tpl63djfct0mcad_i, gm_tpl63djfct0mcad_s};
const gm_tmpl gm_tpl69qlgb4nvkqp = {2u, gm_tpl69qlgb4nvkqp_p, gm_tpl69qlgb4nvkqp_i, gm_tpl69qlgb4nvkqp_s};
const gm_tmpl gm_tpl6gc9e2atg845 = {6u, gm_tpl6gc9e2atg845_p, gm_tpl6gc9e2atg845_i, gm_tpl6gc9e2atg845_s};
const gm_tmpl gm_tpl6lgf07g31gim = {2u, gm_tpl6lgf07g31gim_p, gm_tpl6lgf07g31gim_i, gm_tpl6lgf07g31gim_s};
const gm_tmpl gm_tpl713oonjl3hb2 = {1u, gm_tpl713oonjl3hb2_p, gm_tpl713oonjl3hb2_i, gm_tpl713oonjl3hb2_s};
const gm_tmpl gm_tpl725frec6ncea = {4u, gm_tpl725frec6ncea_p, gm_tpl725frec6ncea_i, gm_tpl725frec6ncea_s};
const gm_tmpl gm_tpl7kmb2inm0gau = {1u, gm_tpl7kmb2inm0gau_p, gm_tpl7kmb2inm0gau_i, gm_tpl7kmb2inm0gau_s};
const gm_tmpl gm_tpl7kp6007qjdtb = {1u, gm_tpl7kp6007qjdtb_p, gm_tpl7kp6007qjdtb_i, gm_tpl7kp6007qjdtb_s};
const gm_tmpl gm_tpl7o4acs2tt6pp = {1u, gm_tpl7o4acs2tt6pp_p, gm_tpl7o4acs2tt6pp_i, gm_tpl7o4acs2tt6pp_s};
const gm_tmpl gm_tpl7oj2vfshts60 = {1u, gm_tpl7oj2vfshts60_p, gm_tpl7oj2vfshts60_i, gm_tpl7oj2vfshts60_s};
const gm_tmpl gm_tpl7pm1mtuteh6j = {1u, gm_tpl7pm1mtuteh6j_p, gm_tpl7pm1mtuteh6j_i, gm_tpl7pm1mtuteh6j_s};
const gm_tmpl gm_tpl82mi3mv6t0is = {2u, gm_tpl82mi3mv6t0is_p, gm_tpl82mi3mv6t0is_i, gm_tpl82mi3mv6t0is_s};
const gm_tmpl gm_tpl87nh31l9js4u = {1u, gm_tpl87nh31l9js4u_p, gm_tpl87nh31l9js4u_i, gm_tpl87nh31l9js4u_s};
const gm_tmpl gm_tpl8e3bstsiunnf = {11u, gm_tpl8e3bstsiunnf_p, gm_tpl8e3bstsiunnf_i, gm_tpl8e3bstsiunnf_s};
const gm_tmpl gm_tpl8q4oglbimjm0 = {1u, gm_tpl8q4oglbimjm0_p, gm_tpl8q4oglbimjm0_i, gm_tpl8q4oglbimjm0_s};
const gm_tmpl gm_tpl9d1siq0c9pir = {1u, gm_tpl9d1siq0c9pir_p, gm_tpl9d1siq0c9pir_i, gm_tpl9d1siq0c9pir_s};
const gm_tmpl gm_tpl9e18q8to9md2 = {5u, gm_tpl9e18q8to9md2_p, gm_tpl9e18q8to9md2_i, gm_tpl9e18q8to9md2_s};
const gm_tmpl gm_tpl9fn8oj7nnnsq = {1u, gm_tpl9fn8oj7nnnsq_p, gm_tpl9fn8oj7nnnsq_i, gm_tpl9fn8oj7nnnsq_s};
const gm_tmpl gm_tpl9red218f96cc = {1u, gm_tpl9red218f96cc_p, gm_tpl9red218f96cc_i, gm_tpl9red218f96cc_s};
const gm_tmpl gm_tpl9rp34se77v4o = {1u, gm_tpl9rp34se77v4o_p, gm_tpl9rp34se77v4o_i, gm_tpl9rp34se77v4o_s};
const gm_tmpl gm_tpl9v8qcr7jilen = {2u, gm_tpl9v8qcr7jilen_p, gm_tpl9v8qcr7jilen_i, gm_tpl9v8qcr7jilen_s};
const gm_tmpl gm_tpla74als5inv2i = {1u, gm_tpla74als5inv2i_p, gm_tpla74als5inv2i_i, gm_tpla74als5inv2i_s};
const gm_tmpl gm_tpla7fg14q9gk8f = {2u, gm_tpla7fg14q9gk8f_p, gm_tpla7fg14q9gk8f_i, gm_tpla7fg14q9gk8f_s};
const gm_tmpl gm_tplahe50smef36f = {3u, gm_tplahe50smef36f_p, gm_tplahe50smef36f_i, gm_tplahe50smef36f_s};
const gm_tmpl gm_tplaljstchd88ft = {2u, gm_tplaljstchd88ft_p, gm_tplaljstchd88ft_i, gm_tplaljstchd88ft_s};
const gm_tmpl gm_tplap4dl087fd4l = {1u, gm_tplap4dl087fd4l_p, gm_tplap4dl087fd4l_i, gm_tplap4dl087fd4l_s};
const gm_tmpl gm_tplb4rog3tmrj9n = {2u, gm_tplb4rog3tmrj9n_p, gm_tplb4rog3tmrj9n_i, gm_tplb4rog3tmrj9n_s};
const gm_tmpl gm_tplbo073da84pkc = {3u, gm_tplbo073da84pkc_p, gm_tplbo073da84pkc_i, gm_tplbo073da84pkc_s};
const gm_tmpl gm_tplbqqnfekph537 = {2u, gm_tplbqqnfekph537_p, gm_tplbqqnfekph537_i, gm_tplbqqnfekph537_s};
const gm_tmpl gm_tplbr4481icc4dg = {2u, gm_tplbr4481icc4dg_p, gm_tplbr4481icc4dg_i, gm_tplbr4481icc4dg_s};
const gm_tmpl gm_tplcne9d7171tqp = {2u, gm_tplcne9d7171tqp_p, gm_tplcne9d7171tqp_i, gm_tplcne9d7171tqp_s};
const gm_tmpl gm_tpld2oe6ri57dvm = {1u, gm_tpld2oe6ri57dvm_p, gm_tpld2oe6ri57dvm_i, gm_tpld2oe6ri57dvm_s};
const gm_tmpl gm_tpld6a9rk5r1ghn = {4u, gm_tpld6a9rk5r1ghn_p, gm_tpld6a9rk5r1ghn_i, gm_tpld6a9rk5r1ghn_s};
const gm_tmpl gm_tpldfm52le63mtn = {2u, gm_tpldfm52le63mtn_p, gm_tpldfm52le63mtn_i, gm_tpldfm52le63mtn_s};
const gm_tmpl gm_tpldg1m204qb08c = {2u, gm_tpldg1m204qb08c_p, gm_tpldg1m204qb08c_i, gm_tpldg1m204qb08c_s};
const gm_tmpl gm_tpldi9jj8a80irn = {1u, gm_tpldi9jj8a80irn_p, gm_tpldi9jj8a80irn_i, gm_tpldi9jj8a80irn_s};
const gm_tmpl gm_tple23ed5kepfqi = {1u, gm_tple23ed5kepfqi_p, gm_tple23ed5kepfqi_i, gm_tple23ed5kepfqi_s};
const gm_tmpl gm_tple34dj6br49e3 = {4u, gm_tple34dj6br49e3_p, gm_tple34dj6br49e3_i, gm_tple34dj6br49e3_s};
const gm_tmpl gm_tple41tg2t64d1i = {3u, gm_tple41tg2t64d1i_p, gm_tple41tg2t64d1i_i, gm_tple41tg2t64d1i_s};
const gm_tmpl gm_tple7l1inipu3bb = {1u, gm_tple7l1inipu3bb_p, gm_tple7l1inipu3bb_i, gm_tple7l1inipu3bb_s};
const gm_tmpl gm_tpleiompgmn2730 = {1u, gm_tpleiompgmn2730_p, gm_tpleiompgmn2730_i, gm_tpleiompgmn2730_s};
const gm_tmpl gm_tplengfdkso35ua = {2u, gm_tplengfdkso35ua_p, gm_tplengfdkso35ua_i, gm_tplengfdkso35ua_s};
const gm_tmpl gm_tpleo7934k1qvrc = {2u, gm_tpleo7934k1qvrc_p, gm_tpleo7934k1qvrc_i, gm_tpleo7934k1qvrc_s};
const gm_tmpl gm_tplep4rfqi7to9g = {8u, gm_tplep4rfqi7to9g_p, gm_tplep4rfqi7to9g_i, gm_tplep4rfqi7to9g_s};
const gm_tmpl gm_tpleugrd3m4ci89 = {1u, gm_tpleugrd3m4ci89_p, gm_tpleugrd3m4ci89_i, gm_tpleugrd3m4ci89_s};
const gm_tmpl gm_tplf0gekbh2mtku = {1u, gm_tplf0gekbh2mtku_p, gm_tplf0gekbh2mtku_i, gm_tplf0gekbh2mtku_s};
const gm_tmpl gm_tplf47ic67et8nk = {3u, gm_tplf47ic67et8nk_p, gm_tplf47ic67et8nk_i, gm_tplf47ic67et8nk_s};
const gm_tmpl gm_tplfc08pcq9dhq6 = {2u, gm_tplfc08pcq9dhq6_p, gm_tplfc08pcq9dhq6_i, gm_tplfc08pcq9dhq6_s};
const gm_tmpl gm_tplffkq5ue6h7rm = {9u, gm_tplffkq5ue6h7rm_p, gm_tplffkq5ue6h7rm_i, gm_tplffkq5ue6h7rm_s};
const gm_tmpl gm_tplfl8u4bjhlh1k = {1u, gm_tplfl8u4bjhlh1k_p, gm_tplfl8u4bjhlh1k_i, gm_tplfl8u4bjhlh1k_s};
const gm_tmpl gm_tplfmqnc0q3nc41 = {3u, gm_tplfmqnc0q3nc41_p, gm_tplfmqnc0q3nc41_i, gm_tplfmqnc0q3nc41_s};
const gm_tmpl gm_tplfpi7koctqa7b = {1u, gm_tplfpi7koctqa7b_p, gm_tplfpi7koctqa7b_i, gm_tplfpi7koctqa7b_s};
const gm_tmpl gm_tplgj9d3igk4i62 = {1u, gm_tplgj9d3igk4i62_p, gm_tplgj9d3igk4i62_i, gm_tplgj9d3igk4i62_s};
const gm_tmpl gm_tplgm9vv1vtdqi9 = {1u, gm_tplgm9vv1vtdqi9_p, gm_tplgm9vv1vtdqi9_i, gm_tplgm9vv1vtdqi9_s};
const gm_tmpl gm_tplgvu725182gad = {3u, gm_tplgvu725182gad_p, gm_tplgvu725182gad_i, gm_tplgvu725182gad_s};
const gm_tmpl gm_tplh05i67kfcnal = {2u, gm_tplh05i67kfcnal_p, gm_tplh05i67kfcnal_i, gm_tplh05i67kfcnal_s};
const gm_tmpl gm_tplh7231rl9trm2 = {3u, gm_tplh7231rl9trm2_p, gm_tplh7231rl9trm2_i, gm_tplh7231rl9trm2_s};
const gm_tmpl gm_tpli3v24a6u14sa = {1u, gm_tpli3v24a6u14sa_p, gm_tpli3v24a6u14sa_i, gm_tpli3v24a6u14sa_s};
const gm_tmpl gm_tpli8aunvo88ks7 = {1u, gm_tpli8aunvo88ks7_p, gm_tpli8aunvo88ks7_i, gm_tpli8aunvo88ks7_s};
const gm_tmpl gm_tpliig5tr0gjn5a = {2u, gm_tpliig5tr0gjn5a_p, gm_tpliig5tr0gjn5a_i, gm_tpliig5tr0gjn5a_s};
const gm_tmpl gm_tplj2nt5hsf4u73 = {1u, gm_tplj2nt5hsf4u73_p, gm_tplj2nt5hsf4u73_i, gm_tplj2nt5hsf4u73_s};
const gm_tmpl gm_tplj4gqj9p0fguq = {2u, gm_tplj4gqj9p0fguq_p, gm_tplj4gqj9p0fguq_i, gm_tplj4gqj9p0fguq_s};
const gm_tmpl gm_tplj7a4hf9tva3v = {1u, gm_tplj7a4hf9tva3v_p, gm_tplj7a4hf9tva3v_i, gm_tplj7a4hf9tva3v_s};
const gm_tmpl gm_tplj8iadiucj6so = {1u, gm_tplj8iadiucj6so_p, gm_tplj8iadiucj6so_i, gm_tplj8iadiucj6so_s};
const gm_tmpl gm_tpljnlsd7076tqd = {2u, gm_tpljnlsd7076tqd_p, gm_tpljnlsd7076tqd_i, gm_tpljnlsd7076tqd_s};
const gm_tmpl gm_tplk1a5101vtct2 = {2u, gm_tplk1a5101vtct2_p, gm_tplk1a5101vtct2_i, gm_tplk1a5101vtct2_s};
const gm_tmpl gm_tplkaran1m5lpqm = {2u, gm_tplkaran1m5lpqm_p, gm_tplkaran1m5lpqm_i, gm_tplkaran1m5lpqm_s};
const gm_tmpl gm_tplkv6ui0mqvq2g = {3u, gm_tplkv6ui0mqvq2g_p, gm_tplkv6ui0mqvq2g_i, gm_tplkv6ui0mqvq2g_s};
const gm_tmpl gm_tplkvqpieru7v5v = {1u, gm_tplkvqpieru7v5v_p, gm_tplkvqpieru7v5v_i, gm_tplkvqpieru7v5v_s};
const gm_tmpl gm_tpll598l7v772rm = {3u, gm_tpll598l7v772rm_p, gm_tpll598l7v772rm_i, gm_tpll598l7v772rm_s};
const gm_tmpl gm_tplm0hmbm6de8ke = {2u, gm_tplm0hmbm6de8ke_p, gm_tplm0hmbm6de8ke_i, gm_tplm0hmbm6de8ke_s};
const gm_tmpl gm_tplmeuuf37dghpi = {2u, gm_tplmeuuf37dghpi_p, gm_tplmeuuf37dghpi_i, gm_tplmeuuf37dghpi_s};
const gm_tmpl gm_tplmf8455dp92a3 = {1u, gm_tplmf8455dp92a3_p, gm_tplmf8455dp92a3_i, gm_tplmf8455dp92a3_s};
const gm_tmpl gm_tplmjp2t6uo60tb = {2u, gm_tplmjp2t6uo60tb_p, gm_tplmjp2t6uo60tb_i, gm_tplmjp2t6uo60tb_s};
const gm_tmpl gm_tplmm8hld32929h = {2u, gm_tplmm8hld32929h_p, gm_tplmm8hld32929h_i, gm_tplmm8hld32929h_s};
const gm_tmpl gm_tplmoo8v17lb0ql = {7u, gm_tplmoo8v17lb0ql_p, gm_tplmoo8v17lb0ql_i, gm_tplmoo8v17lb0ql_s};
const gm_tmpl gm_tplmpc7ghuokash = {2u, gm_tplmpc7ghuokash_p, gm_tplmpc7ghuokash_i, gm_tplmpc7ghuokash_s};
const gm_tmpl gm_tplmvdorhbvm2qt = {6u, gm_tplmvdorhbvm2qt_p, gm_tplmvdorhbvm2qt_i, gm_tplmvdorhbvm2qt_s};
const gm_tmpl gm_tpln1554he46gkc = {1u, gm_tpln1554he46gkc_p, gm_tpln1554he46gkc_i, gm_tpln1554he46gkc_s};
const gm_tmpl gm_tplneoolql7n1n7 = {4u, gm_tplneoolql7n1n7_p, gm_tplneoolql7n1n7_i, gm_tplneoolql7n1n7_s};
const gm_tmpl gm_tplom6fga2t4kfv = {1u, gm_tplom6fga2t4kfv_p, gm_tplom6fga2t4kfv_i, gm_tplom6fga2t4kfv_s};
const gm_tmpl gm_tplopbg40ai4id4 = {1u, gm_tplopbg40ai4id4_p, gm_tplopbg40ai4id4_i, gm_tplopbg40ai4id4_s};
const gm_tmpl gm_tplovio05rtno6h = {1u, gm_tplovio05rtno6h_p, gm_tplovio05rtno6h_i, gm_tplovio05rtno6h_s};
const gm_tmpl gm_tplovoda71kp04v = {2u, gm_tplovoda71kp04v_p, gm_tplovoda71kp04v_i, gm_tplovoda71kp04v_s};
const gm_tmpl gm_tplpkv0id9984vo = {5u, gm_tplpkv0id9984vo_p, gm_tplpkv0id9984vo_i, gm_tplpkv0id9984vo_s};
const gm_tmpl gm_tplpkvu14cg936d = {5u, gm_tplpkvu14cg936d_p, gm_tplpkvu14cg936d_i, gm_tplpkvu14cg936d_s};
const gm_tmpl gm_tplpnk24geo6qd8 = {2u, gm_tplpnk24geo6qd8_p, gm_tplpnk24geo6qd8_i, gm_tplpnk24geo6qd8_s};
const gm_tmpl gm_tplptfb9kvaaidf = {2u, gm_tplptfb9kvaaidf_p, gm_tplptfb9kvaaidf_i, gm_tplptfb9kvaaidf_s};
const gm_tmpl gm_tplq0stkp3a31gd = {5u, gm_tplq0stkp3a31gd_p, gm_tplq0stkp3a31gd_i, gm_tplq0stkp3a31gd_s};
const gm_tmpl gm_tplq11qqgpg1tv1 = {3u, gm_tplq11qqgpg1tv1_p, gm_tplq11qqgpg1tv1_i, gm_tplq11qqgpg1tv1_s};
const gm_tmpl gm_tplq8t63lu2docj = {1u, gm_tplq8t63lu2docj_p, gm_tplq8t63lu2docj_i, gm_tplq8t63lu2docj_s};
const gm_tmpl gm_tplqnufra7h2p1s = {1u, gm_tplqnufra7h2p1s_p, gm_tplqnufra7h2p1s_i, gm_tplqnufra7h2p1s_s};
const gm_tmpl gm_tplqstpsk3jkk1c = {1u, gm_tplqstpsk3jkk1c_p, gm_tplqstpsk3jkk1c_i, gm_tplqstpsk3jkk1c_s};
const gm_tmpl gm_tplr869c1s382eh = {2u, gm_tplr869c1s382eh_p, gm_tplr869c1s382eh_i, gm_tplr869c1s382eh_s};
const gm_tmpl gm_tplrivm1rlf1ps3 = {2u, gm_tplrivm1rlf1ps3_p, gm_tplrivm1rlf1ps3_i, gm_tplrivm1rlf1ps3_s};
const gm_tmpl gm_tplrp7ukmgscavj = {3u, gm_tplrp7ukmgscavj_p, gm_tplrp7ukmgscavj_i, gm_tplrp7ukmgscavj_s};
const gm_tmpl gm_tpls3402qmr7otb = {2u, gm_tpls3402qmr7otb_p, gm_tpls3402qmr7otb_i, gm_tpls3402qmr7otb_s};
const gm_tmpl gm_tplsgoark2bt8qs = {1u, gm_tplsgoark2bt8qs_p, gm_tplsgoark2bt8qs_i, gm_tplsgoark2bt8qs_s};
const gm_tmpl gm_tplsl0pki4ptj5n = {3u, gm_tplsl0pki4ptj5n_p, gm_tplsl0pki4ptj5n_i, gm_tplsl0pki4ptj5n_s};
const gm_tmpl gm_tplsm5f7cplsvdp = {2u, gm_tplsm5f7cplsvdp_p, gm_tplsm5f7cplsvdp_i, gm_tplsm5f7cplsvdp_s};
const gm_tmpl gm_tplt1qet9kkgdjv = {3u, gm_tplt1qet9kkgdjv_p, gm_tplt1qet9kkgdjv_i, gm_tplt1qet9kkgdjv_s};
const gm_tmpl gm_tplt5hu85fc8epn = {4u, gm_tplt5hu85fc8epn_p, gm_tplt5hu85fc8epn_i, gm_tplt5hu85fc8epn_s};
const gm_tmpl gm_tpltbjeg9j1cop1 = {3u, gm_tpltbjeg9j1cop1_p, gm_tpltbjeg9j1cop1_i, gm_tpltbjeg9j1cop1_s};
const gm_tmpl gm_tpltf48r6d8b3mv = {1u, gm_tpltf48r6d8b3mv_p, gm_tpltf48r6d8b3mv_i, gm_tpltf48r6d8b3mv_s};
const gm_tmpl gm_tpltm9r5n97je13 = {1u, gm_tpltm9r5n97je13_p, gm_tpltm9r5n97je13_i, gm_tpltm9r5n97je13_s};
const gm_tmpl gm_tplu65jn8nvmavg = {1u, gm_tplu65jn8nvmavg_p, gm_tplu65jn8nvmavg_i, gm_tplu65jn8nvmavg_s};
const gm_tmpl gm_tplue01enectvb0 = {1u, gm_tplue01enectvb0_p, gm_tplue01enectvb0_i, gm_tplue01enectvb0_s};
const gm_tmpl gm_tplui184heavke2 = {1u, gm_tplui184heavke2_p, gm_tplui184heavke2_i, gm_tplui184heavke2_s};
const gm_tmpl gm_tplupuvr4efpn1v = {1u, gm_tplupuvr4efpn1v_p, gm_tplupuvr4efpn1v_i, gm_tplupuvr4efpn1v_s};
const gm_tmpl gm_tplurkkmrij8g4f = {2u, gm_tplurkkmrij8g4f_p, gm_tplurkkmrij8g4f_i, gm_tplurkkmrij8g4f_s};
const gm_tmpl gm_tplut5h6m1atjoq = {1u, gm_tplut5h6m1atjoq_p, gm_tplut5h6m1atjoq_i, gm_tplut5h6m1atjoq_s};
const gm_tmpl gm_tpluuksm24afvp0 = {1u, gm_tpluuksm24afvp0_p, gm_tpluuksm24afvp0_i, gm_tpluuksm24afvp0_s};
const gm_tmpl gm_tplv1cj36rb6m0h = {1u, gm_tplv1cj36rb6m0h_p, gm_tplv1cj36rb6m0h_i, gm_tplv1cj36rb6m0h_s};
const gm_tmpl gm_tplvlqrdo11rh5u = {2u, gm_tplvlqrdo11rh5u_p, gm_tplvlqrdo11rh5u_i, gm_tplvlqrdo11rh5u_s};
const gm_tmpl gm_tplvqfop4uu1u5q = {2u, gm_tplvqfop4uu1u5q_p, gm_tplvqfop4uu1u5q_i, gm_tplvqfop4uu1u5q_s};
const gm_tmpl_piece gm_tpl00eps1l57c5a_p[] = {{gm_sauf6ibu7mnba, 4}, {gm_s9b7nekk74u38, 2}, {gm_srqmunh3ba86d, 19}};
const gm_tmpl_piece gm_tpl0djpliea0o38_p[] = {{gm_som0q53jqvjh3, 4}, {gm_s2v8uomf8pkfv, 12}, {gm_sg5gdnrith2i6, 2}, {gm_s0m0qaokk51g0, 3}, {gm_s41uc8v0dkl4a, 14}, {gm_sg5gdnrith2i6, 2}, {gm_s0m0qaokk51g0, 3}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tpl0eumfheo3vtt_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s8p032eorpf80, 2}};
const gm_tmpl_piece gm_tpl0fpifsdum8e8_p[] = {{gm_sdark9dtsgt1q, 40}, {gm_sog9gpimub31i, 6}, {gm_slqtt99r493q9, 101}};
const gm_tmpl_piece gm_tpl0o80ilivc5vg_p[] = {{gm_sqqtsglgb4lu3, 27}, {gm_sru4dh297ccek, 18}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl1dirc8ldrsao_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_smooaouqmm8dj, 1}, {gm_s9q38m4ka466q, 31}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl1okik3clcoee_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s9cg9729snds3, 13}, {gm_sa0kbl9vbckel, 7}, {gm_southrlg4k72m, 5}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl1qq6rf1tb5ds_p[] = {{gm_sfne4e7hfo6ag, 50}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl1rdf0mm7rjgv_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s5bfofp3bg4br, 8}, {gm_snukl6jqep6jf, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl1trglbf33oss_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sadbpc0umj5ds, 128}};
const gm_tmpl_piece gm_tpl2btkd0vtln0o_p[] = {{gm_svlbiokurll04, 11}, {gm_s872048h9ttis, 25}};
const gm_tmpl_piece gm_tpl2kgmgv2ueqo4_p[] = {{gm_s3mbo1s262isg, 13}, {gm_s148evlodt315, 17}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl2mc2g7rvq97h_p[] = {{gm_smo0ade7fakou, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl33jf6q62dk07_p[] = {{gm_s4vnlpe2ovpj8, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl3bdcsso3qmi0_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_sao4mumvadoct, 3}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl48h8br68c917_p[] = {{gm_s3p0rbs9hc3lg, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl4gs3p00joms4_p[] = {{gm_s4oil3epcv041, 2}, {gm_s33h2lce46bnm, 8}, {gm_s8qpjmalo4drt, 12}};
const gm_tmpl_piece gm_tpl54tnh29jjfju_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sl66hhhp1j2a6, 13}, {gm_s0mph2pjoa3np, 16}, {gm_sjnkguo0atpm5, 2}};
const gm_tmpl_piece gm_tpl578lpoev0s9s_p[] = {{gm_secrjke11f3ph, 12}, {gm_s1i48s61oiget, 33}, {gm_sfpnp190uvmtl, 58}, {gm_sjcdr1cibbeq6, 63}, {gm_s9blr7hh7gofq, 53}, {gm_s5rf946siff22, 28}, {gm_s70j71mp70pdq, 13}, {gm_sc8obklajb0e7, 39}};
const gm_tmpl_piece gm_tpl59iq1fkasntv_p[] = {{gm_s7o8vapurd6a7, 11}, {gm_sk754mj3p1el6, 1}, {gm_stshdb5m6rl63, 4}, {gm_smooaouqmm8dj, 1}, {gm_sg5gdnrith2i6, 2}, {gm_s6s4ngfaj87vv, 4}, {gm_smooaouqmm8dj, 1}, {gm_sg5gdnrith2i6, 2}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tpl59s4m8f706c9_p[] = {{gm_s1a1820qk5dro, 22}, {gm_sk6k62bfi6ka6, 18}, {gm_spiov306ab2eh, 9}};
const gm_tmpl_piece gm_tpl5g0hj2vn6uah_p[] = {{gm_sa5jkah09l2ke, 19}, {gm_smooaouqmm8dj, 1}, {gm_sr462lclo52fq, 7}};
const gm_tmpl_piece gm_tpl5h4mc65ti3jt_p[] = {{gm_sb23l4chfnd3f, 9}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl5hoqa36vdivk_p[] = {{gm_s74v1q63ilf9i, 121}};
const gm_tmpl_piece gm_tpl6186pbdul6ge_p[] = {{gm_sq43o0crfp05h, 17}, {gm_s4mqk7h9f98g3, 29}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl61lhai9t1j0r_p[] = {{gm_s21hldp50but8, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl6d7dqphpmhs7_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl6lgf07g31gim_p[] = {{gm_svsm5u96riots, 17}, {gm_s8eis4410oprq, 20}, {gm_sn0d6pm4psq1h, 20}};
const gm_tmpl_piece gm_tpl6nq0lpkkblpc_p[] = {{gm_st7fm661apctp, 16}, {gm_stt50isac07pf, 45}};
const gm_tmpl_piece gm_tpl6qj65gvm8vp3_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_smooaouqmm8dj, 1}, {gm_s0m0qaokk51g0, 3}, {gm_sg5gdnrith2i6, 2}, {gm_s2g22j1o1t23e, 3}, {gm_se0kk0u6b53ko, 5}};
const gm_tmpl_piece gm_tpl6vbod7vja73l_p[] = {{gm_s7i7uukpl183c, 3}, {gm_s3p0rbs9hc3lg, 1}, {gm_situapcg7atp6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl75d11no80fsi_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sefk7cselekki, 2}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl7da8g7lhjmr1_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s77ek30pr0obt, 69}};
const gm_tmpl_piece gm_tpl84h7350ko1q9_p[] = {{gm_sg3tbh7ao0hd4, 13}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl8n8tqc0am7tv_p[] = {{gm_sojaiddkilno8, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl8q4oglbimjm0_p[] = {{gm_sdv4asmg9feh5, 11}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl9aq9a9o4f6b1_p[] = {{gm_savkl1knf20fd, 10}, {gm_s0116oq3lk1rs, 3}};
const gm_tmpl_piece gm_tpl9d622ubds6jn_p[] = {{gm_snh0sl2cdagdn, 12}, {gm_sgbklk5omjecv, 28}};
const gm_tmpl_piece gm_tpl9ft3vu1e30uh_p[] = {{gm_spjfgtrrvac57, 13}, {gm_s9f47s6tkuln3, 41}};
const gm_tmpl_piece gm_tpl9kt3nn7p3a92_p[] = {{gm_sasdd0129vf8p, 19}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpla5rqmr49dnnk_p[] = {{gm_sait90vqr6gam, 32}, {gm_s0b795193rvs2, 6}, {gm_s65dghs61r7cp, 12}, {gm_s0b795193rvs2, 6}, {gm_saqgvkkehjsjb, 32}};
const gm_tmpl_piece gm_tplad88kt6677ij_p[] = {{gm_s45i8231l5fma, 9}, {gm_sr5hmn4fnbh3s, 2}};
const gm_tmpl_piece gm_tplaemahh05v026_p[] = {{gm_su5bsj1nioctr, 21}, {gm_svdl0vjc2ha7u, 49}};
const gm_tmpl_piece gm_tplahe2bplk207i_p[] = {{gm_sktovpoobab1h, 22}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplb2s3lfi50rhi_p[] = {{gm_sp0bci8i8o3nt, 2}, {gm_s3p65h6c1goi8, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplbm5ip0ejsndh_p[] = {{gm_svd1idu6ksvnb, 89}, {gm_spncc9hduhmp8, 32}, {gm_s0m0qaokk51g0, 3}, {gm_sifqpftcv49j6, 21}};
const gm_tmpl_piece gm_tplbr5d1kr4l84u_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_se3b4jalim8at, 5}};
const gm_tmpl_piece gm_tplc1emmpcosf7b_p[] = {{gm_slsmq9u0kk3l3, 5}, {gm_sfdbfrv46lihd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplc602b53sq3fq_p[] = {{gm_snrp4gafesl8r, 25}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplc809u7fr7kg6_p[] = {{gm_s1g69u68g0ra5, 2}, {gm_sskc9227875lf, 8}, {gm_s8eoogq65pabj, 43}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplcb1495nujsb7_p[] = {{gm_smooaouqmm8dj, 1}, {gm_shem79vgdue54, 4}, {gm_s1asl1e1tvb0k, 1}, {gm_s9tdiht68h68o, 3}, {gm_s1p9digtc20ub, 6}, {gm_s1asl1e1tvb0k, 1}, {gm_sj0tu4mea4egk, 4}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tplck20jih4okbk_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s66b184memqnd, 3}, {gm_s06sbklusedgl, 4}, {gm_s1asl1e1tvb0k, 1}, {gm_s9bnhibq0fug8, 4}, {gm_s1asl1e1tvb0k, 1}, {gm_sdugj3qbhl84q, 4}, {gm_s1asl1e1tvb0k, 1}, {gm_s9bnhibq0fug8, 4}, {gm_s1asl1e1tvb0k, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplcodktjps2a5r_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s3jee7k0fg1iu, 59}, {gm_si3gl13ja6i29, 6}};
const gm_tmpl_piece gm_tplcq107msa8ktd_p[] = {{gm_su625mqe35g86, 48}, {gm_spnad0ot4gagr, 9}};
const gm_tmpl_piece gm_tpldti7tgsj3l9q_p[] = {{gm_shg24ogv0rnt4, 13}, {gm_sp7cdd0n91vli, 7}, {gm_sgnt3t4lgofos, 34}};
const gm_tmpl_piece gm_tple59d4hgjgp3n_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s39mljh669qgl, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpleg5aqdp4emfg_p[] = {{gm_sgc342kkehoor, 17}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpleiji4s5drk3o_p[] = {{gm_sa8k1i3b5phk8, 23}, {gm_stk9qd6rl9jdj, 20}, {gm_si1kalsj77bue, 40}, {gm_sp02qqgucmpt7, 2}, {gm_sdtnu56jsuhl2, 7}};
const gm_tmpl_piece gm_tplf2fho9tvid0p_p[] = {{gm_sj9krj49k3580, 9}, {gm_s5ndb61nne1fg, 57}};
const gm_tmpl_piece gm_tplf9jp9gfh0eik_p[] = {{gm_s16mf4cvajh59, 12}, {gm_s01tfkbjoijgc, 22}};
const gm_tmpl_piece gm_tplfc08pcq9dhq6_p[] = {{gm_sulvvqvd5gcql, 14}, {gm_s1karb2397v3p, 19}, {gm_sb1t57j9241lh, 73}};
const gm_tmpl_piece gm_tplghi16hba81gr_p[] = {{gm_stmsadvf54k73, 2}, {gm_sk0h761p8pjoe, 42}};
const gm_tmpl_piece gm_tplh5ff53j0j0d2_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sk7ckkvc4fg11, 27}};
const gm_tmpl_piece gm_tplh8soes50a6ps_p[] = {{gm_s47db08p2n3lj, 2}, {gm_ssqifgr2icd6s, 2}, {gm_s2053hhvf16fm, 1}};
const gm_tmpl_piece gm_tplhojm4dgu514i_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_scs1evojsik8q, 3}, {gm_snukl6jqep6jf, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplhos3sjrj7v9v_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s0nkgagpnq9jc, 57}};
const gm_tmpl_piece gm_tplhsjoaouq0t9r_p[] = {{gm_squ28hiip8ira, 12}, {gm_sf0p9o7g7fr6l, 6}, {gm_sg398rgmck67b, 3}};
const gm_tmpl_piece gm_tplhu5cefj26aau_p[] = {{gm_slq0l63qf1dvs, 10}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpli1qpa76dm073_p[] = {{gm_sb8bm71lgsqi0, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpli3i5m2srtl1a_p[] = {{gm_slfcjb9tfk917, 26}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpli8i2223b0cge_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s0lp1t3ib9nap, 68}, {gm_sgc7crh43q9tj, 5}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpliufjdlri3svp_p[] = {{gm_sdc36oketvdk3, 3}, {gm_sl3q52ep6aa53, 1}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplj57b11lvidge_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sq53ajg2dhrbb, 48}, {gm_sfg1v6bqcbbav, 9}};
const gm_tmpl_piece gm_tpljbco1er3agg5_p[] = {{gm_saed870gk04of, 13}, {gm_snenkhfev166s, 2}, {gm_s3hinmnodmkmv, 20}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpljtd2ora02kne_p[] = {{gm_suh21tg0nqmfn, 9}, {gm_svgk3n4sk1uat, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplk1botso018is_p[] = {{gm_s87p55h1isc6m, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplk6g6bjh5rkat_p[] = {{gm_shmdne5cle16i, 7}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplkd07482m1uv1_p[] = {{gm_siamquc19uikr, 1}, {gm_s4minps7q6ask, 12}, {gm_sg3dnv3iaqhkk, 7}};
const gm_tmpl_piece gm_tplkfag0fic60vv_p[] = {{gm_sel5oh1k2839e, 11}, {gm_s2lldqflqcpmt, 2}};
const gm_tmpl_piece gm_tplkm7hvhnk1mpd_p[] = {{gm_sab3up0q2ufi2, 36}, {gm_sce17b5bgr106, 37}};
const gm_tmpl_piece gm_tplknfbq49i74sp_p[] = {{gm_s7h9qsm54pb7m, 5}, {gm_snukl6jqep6jf, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplkodpfg3ik1kh_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sm7s66sg1itc1, 3}};
const gm_tmpl_piece gm_tpll738pfnpjq8c_p[] = {{gm_sdf319kmi28bu, 16}, {gm_srji1enk20v8f, 20}};
const gm_tmpl_piece gm_tpllm484u6fuiq3_p[] = {{gm_st7a1scb61101, 15}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tpllqbinchipsao_p[] = {{gm_s5lqhiu2bn6of, 7}, {gm_s8dbdqj1sqibj, 2}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplm01msh3jahhc_p[] = {{gm_sjojf6rrbl49u, 5}, {gm_s39mljh669qgl, 1}};
const gm_tmpl_piece gm_tplm26197gg11b1_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_ssoql90i47eij, 45}, {gm_sfvlma33khle8, 10}};
const gm_tmpl_piece gm_tplmgfdkn914lr7_p[] = {{gm_sle8ns3533bst, 15}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplmkb4jrr2jqel_p[] = {{gm_s9aatfmgqhb47, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpln38mjgenps81_p[] = {{gm_s6g8mt9e5cjjr, 10}, {gm_s8tadn8f0l2a8, 20}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplncn0njcasr6v_p[] = {{gm_som0q53jqvjh3, 4}, {gm_sbnuvhnotkfkr, 4}, {gm_s4dun9lv4h66e, 3}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplngknbnp9i821_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sbf1f7fu8bvpt, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplnnlu3i25296k_p[] = {{gm_se2825l04cfqv, 9}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplnodn319tb55r_p[] = {{gm_snfsrvfr6vnkt, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplnokap11rv9jr_p[] = {{gm_sd5g4r2t5gcbk, 24}, {gm_soeo46rfuspd5, 31}};
const gm_tmpl_piece gm_tplo66949vs5pfo_p[] = {{gm_smooaouqmm8dj, 1}, {gm_sa132smnv97ed, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplob0n62u6gqqu_p[] = {{gm_sc9goq69s6n9d, 36}, {gm_sjcm18p35o9rq, 3}, {gm_sg5gdnrith2i6, 2}, {gm_s3p0rbs9hc3lg, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_scs1evojsik8q, 3}, {gm_snukl6jqep6jf, 3}, {gm_sehf1ajl5jbrm, 5}, {gm_sqkn3op33hp4i, 23}};
const gm_tmpl_piece gm_tplogtdrvl783rp_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sao4mumvadoct, 3}, {gm_sigup1gvr7a13, 4}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplopnhfma5is23_p[] = {{gm_suh21tg0nqmfn, 9}, {gm_s6f3urtqqu41d, 15}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplovio05rtno6h_p[] = {{gm_saeqiapbqfqhj, 27}, {gm_s3la5l2o2cgbq, 42}};
const gm_tmpl_piece gm_tplp3856qa72vhf_p[] = {{gm_s71712nhgrg2u, 14}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplp7srseh4nakh_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smooaouqmm8dj, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplq22c8v3q90vp_p[] = {{gm_sqebno1t889gt, 32}, {gm_sv44h36stbh8s, 6}};
const gm_tmpl_piece gm_tplq2990pmh4vlq_p[] = {{gm_s1mpnj2pft90s, 12}, {gm_sqtdrs7a8a9fj, 4}, {gm_sjdmecn43mg7g, 4}, {gm_s91vt5u8rghg3, 2}};
const gm_tmpl_piece gm_tplq75gqr5tvlmd_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sajhum9b4nr96, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplq85e99v067d0_p[] = {{gm_s0d1hchv6cdbo, 10}, {gm_sreop6h89ulb0, 17}};
const gm_tmpl_piece gm_tplqd2g84l5ne39_p[] = {{gm_so7svtiv1a8q1, 4}, {gm_smooaouqmm8dj, 1}, {gm_s927d308r5uo5, 5}};
const gm_tmpl_piece gm_tplqgt00aqumuje_p[] = {{gm_sfsnsm5njae7n, 18}, {gm_sobma8mhfoeul, 5}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tplqijsf4gm2gj7_p[] = {{gm_s3plkb3in5251, 8}, {gm_skictdhaf7k5v, 5}, {gm_sjqp7nokhg4lk, 4}};
const gm_tmpl_piece gm_tplqjo10upi8bs6_p[] = {{gm_sd6t9e70pfcub, 28}, {gm_sfm6vc4bhnr4s, 43}};
const gm_tmpl_piece gm_tplqnml5avaeikk_p[] = {{gm_s3tfok7urjm2v, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplrbicm1oan2em_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s2c267emk2nni, 5}};
const gm_tmpl_piece gm_tplrcmh11f2ocju_p[] = {{gm_slh6d6uosdbkg, 34}, {gm_s6gohqbjroq8g, 12}};
const gm_tmpl_piece gm_tplrgc9dqk5ofi0_p[] = {{gm_so9fi6r28770a, 2}, {gm_srv4dcfccuset, 2}, {gm_sqtomu4j7hl3d, 5}, {gm_slnbdrs18rons, 5}};
const gm_tmpl_piece gm_tplrlqq48dtu7p5_p[] = {{gm_su857f8o8i6a0, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplsbup40nbd6sp_p[] = {{gm_s9qh8a4q89apd, 17}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplso413blsqnmm_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_sigup1gvr7a13, 4}, {gm_svnpflkpvd513, 4}, {gm_siscc5ella8ma, 3}};
const gm_tmpl_piece gm_tpltb9h1t5060dp_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sbp7rkf7ng8nb, 32}, {gm_svfn64lgobnrm, 47}};
const gm_tmpl_piece gm_tpltdbm1hrk9ig9_p[] = {{gm_ssrccrjt0tehb, 38}, {gm_sfaa1tvv8ddgg, 15}};
const gm_tmpl_piece gm_tpltpdi9dr9uccc_p[] = {{gm_sg7h8lcattjoq, 12}, {gm_svs91tvrok38m, 6}, {gm_sgfqei77bsia8, 3}, {gm_stuutd7nfq21h, 2}, {gm_spvqf4hejjdbj, 6}, {gm_skitlfth41vkq, 6}, {gm_sn2nv9doqtqt3, 4}, {gm_sr8plc781smp0, 7}, {gm_smuct353cc4hq, 4}, {gm_srhn9tdfkutrk, 6}};
const gm_tmpl_piece gm_tpltrvmjk8jhmh7_p[] = {{gm_sps7gfr3iknaa, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplu272587ugnvi_p[] = {{gm_sd9ri1vmgds82, 8}, {gm_svth7kg659g2i, 12}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplu49icuspir05_p[] = {{gm_shb915r3l65ul, 2}, {gm_sajv8cd7k86pe, 2}, {gm_s2053hhvf16fm, 1}};
const gm_tmpl_piece gm_tplu5a7am6918r4_p[] = {{gm_so9fi6r28770a, 2}, {gm_seetp00i0e1ol, 7}};
const gm_tmpl_piece gm_tplulq1qidn3nog_p[] = {{gm_sso6pgmtg5r11, 2}, {gm_svfcida1o1pq3, 6}, {gm_sajv8cd7k86pe, 2}, {gm_sa5kad76tohle, 2}};
const gm_tmpl_piece gm_tplun02iesa1r5k_p[] = {{gm_so514oj5nbhcu, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplut5h6m1atjoq_p[] = {{gm_sn8c4o9a7lthb, 27}, {gm_sej0mmp3fhvu3, 19}};
const gm_tmpl_piece gm_tplutkid6t0497p_p[] = {{gm_sfu1s4a4bo4he, 24}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpluvvj643rir9m_p[] = {{gm_s57nltf5qe9ik, 34}};
const gm_tmpl_piece gm_tplv8uh6lopnmo9_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_shde4bsckk9mt, 3}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplvdkp4jmav7jr_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sn8d077r4fgpq, 25}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplvp8cbldhvmbl_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sk2jetusccfle, 13}, {gm_sg7ehu0788odv, 7}};
const gm_tmpl_piece gm_tplvvra4j0j9pnt_p[] = {{gm_som0q53jqvjh3, 4}, {gm_s6t4r831mukdr, 2}};
const uint32_t gm_tpl01td1tko3qio_i[] = {0u, 1u};
const uint32_t gm_tpl0ej2jrvho6u0_i[] = {0u};
const uint32_t gm_tpl0o2pvt74r1jo_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl0ouup31b2m3a_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tpl0tr163o4bba1_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl0v0dinrpdv6d_i[] = {0u};
const uint32_t gm_tpl1kmako3cfauf_i[] = {0u};
const uint32_t gm_tpl1rfj3tqlepqo_i[] = {0u};
const uint32_t gm_tpl20t94jlvdndv_i[] = {0u};
const uint32_t gm_tpl2f9qqcjkh29p_i[] = {0u};
const uint32_t gm_tpl344kemfor61g_i[] = {0u};
const uint32_t gm_tpl3fu53qt58qjh_i[] = {0u};
const uint32_t gm_tpl4cbbis3gd1k3_i[] = {0u, 1u};
const uint32_t gm_tpl4da5g6o10ghc_i[] = {0u};
const uint32_t gm_tpl4dq73nmettt5_i[] = {0u};
const uint32_t gm_tpl4mruu7fp92bn_i[] = {0u, 1u};
const uint32_t gm_tpl58k6ai39p40h_i[] = {0u, 1u};
const uint32_t gm_tpl5b7905cihaqk_i[] = {0u};
const uint32_t gm_tpl5qkek6smv4rg_i[] = {0u};
const uint32_t gm_tpl6e64glr8mpiv_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl6tarij4067fr_i[] = {0u, 1u};
const uint32_t gm_tpl75d11no80fsi_i[] = {0u, 1u};
const uint32_t gm_tpl76mlv2nmth18_i[] = {0u, 1u};
const uint32_t gm_tpl7f353bgqsspm_i[] = {0u, 1u};
const uint32_t gm_tpl7qhjt2sh6hk9_i[] = {0u, 1u};
const uint32_t gm_tpl82mi3mv6t0is_i[] = {0u, 1u};
const uint32_t gm_tpl83rrg6kuoi28_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl8c0nr5c8mas7_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl8eucsm7tjmm0_i[] = {0u};
const uint32_t gm_tpl8s8bnem30e1s_i[] = {0u, 1u};
const uint32_t gm_tpl9rm8d4b25q2c_i[] = {0u};
const uint32_t gm_tpla0dc0a9b9i8b_i[] = {0u};
const uint32_t gm_tplak7vr9q0b05e_i[] = {0u};
const uint32_t gm_tplb4rog3tmrj9n_i[] = {0u, 1u};
const uint32_t gm_tplbcublle8ivup_i[] = {0u};
const uint32_t gm_tplbfdkthp45ai4_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tplbj4npuroda3f_i[] = {0u, 1u, 2u};
const uint32_t gm_tplbmcpcu1c6osb_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplbntf5vbeo67s_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplbr4481icc4dg_i[] = {0u, 1u};
const uint32_t gm_tplc0d2186db2jt_i[] = {0u};
const uint32_t gm_tplc47d0vivqs48_i[] = {0u};
const uint32_t gm_tplc5cre0uqposd_i[] = {0u, 1u};
const uint32_t gm_tplcssa18c20t1h_i[] = {0u, 1u};
const uint32_t gm_tplde4760b0jcjn_i[] = {0u, 1u};
const uint32_t gm_tpldsui47p71ms3_i[] = {0u};
const uint32_t gm_tplec2d6tt24j0q_i[] = {0u};
const uint32_t gm_tpleg5aqdp4emfg_i[] = {0u, 1u};
const uint32_t gm_tplemu1bmibr9ve_i[] = {0u};
const uint32_t gm_tplf9q60in6m019_i[] = {0u, 1u};
const uint32_t gm_tplfsstr25ojml5_i[] = {0u};
const uint32_t gm_tplg3ifbt1a32e1_i[] = {0u, 1u, 2u};
const uint32_t gm_tplgm3gpate6ntg_i[] = {0u, 1u, 2u};
const uint32_t gm_tplh1ftcjvggl75_i[] = {0u, 1u, 2u};
const uint32_t gm_tplh7ffbsfnitkh_i[] = {0u, 1u};
const uint32_t gm_tplhsmbcv8t80v3_i[] = {0u, 1u, 2u};
const uint32_t gm_tplhtbs9350pjmq_i[] = {0u, 1u, 2u};
const uint32_t gm_tplhv087vo2q53g_i[] = {0u};
const uint32_t gm_tpli0tmonaamd45_i[] = {0u};
const uint32_t gm_tpli3v24a6u14sa_i[] = {0u};
const uint32_t gm_tpli9uflldtkfq3_i[] = {0u, 1u};
const uint32_t gm_tplif9lfomksqi9_i[] = {0u};
const uint32_t gm_tplijibrlknrr0j_i[] = {0u};
const uint32_t gm_tpliucrr7pqi5es_i[] = {0u};
const uint32_t gm_tplj6bgc315nev3_i[] = {0u};
const uint32_t gm_tpljm82793skdqj_i[] = {0u, 1u};
const uint32_t gm_tpljucl1tv02je2_i[] = {0u};
const uint32_t gm_tpljueetjft1ril_i[] = {0u, 1u};
const uint32_t gm_tpll408251sp58f_i[] = {0u};
const uint32_t gm_tpllak8uc09ui7v_i[] = {0u, 1u};
const uint32_t gm_tplljgqo309tg8i_i[] = {0u, 1u, 2u};
const uint32_t gm_tpllmseu8g0oa4p_i[] = {0u};
const uint32_t gm_tpllp788bsiqs1r_i[] = {0u};
const uint32_t gm_tplm01msh3jahhc_i[] = {0u};
const uint32_t gm_tplm4g02ceml4qq_i[] = {0u};
const uint32_t gm_tplm7tetbq1snr9_i[] = {0u, 1u};
const uint32_t gm_tplmg7sb8gq6o3a_i[] = {0u};
const uint32_t gm_tplmnlel5aohei6_i[] = {0u};
const uint32_t gm_tplmo1fik79j6ea_i[] = {0u};
const uint32_t gm_tpln1ol2o7bp7d9_i[] = {0u, 1u};
const uint32_t gm_tplnbsaptme3355_i[] = {0u};
const uint32_t gm_tplncscrjg4euhr_i[] = {0u, 1u};
const uint32_t gm_tplngknbnp9i821_i[] = {0u, 1u};
const uint32_t gm_tplnkb386hrc6va_i[] = {0u, 1u, 2u};
const uint32_t gm_tplnv17naljkeai_i[] = {0u, 1u};
const uint32_t gm_tplo203818ggfa8_i[] = {0u};
const uint32_t gm_tplo9jqsuhc8mto_i[] = {0u, 1u, 2u};
const uint32_t gm_tploc8iqi9f2el1_i[] = {0u, 1u, 2u};
const uint32_t gm_tplodcipjau6eqr_i[] = {0u, 1u};
const uint32_t gm_tplofbca76togmi_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tplogtdrvl783rp_i[] = {0u, 1u, 2u};
const uint32_t gm_tplopmhgmch9jsj_i[] = {0u};
const uint32_t gm_tplovio05rtno6h_i[] = {0u};
const uint32_t gm_tplp3l2s17nqpoi_i[] = {0u};
const uint32_t gm_tplpa402pkgji4o_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplpaq33rl4cnb8_i[] = {0u, 1u};
const uint32_t gm_tplpehi2hdi7j7m_i[] = {0u, 1u, 2u};
const uint32_t gm_tplpqtqehhhq7oj_i[] = {0u, 1u};
const uint32_t gm_tplpsmnsqmt7n3e_i[] = {0u};
const uint32_t gm_tplpv6nab1nov2l_i[] = {0u};
const uint32_t gm_tplqbglsd979t5c_i[] = {0u, 1u};
const uint32_t gm_tplqnufra7h2p1s_i[] = {0u};
const uint32_t gm_tplr0qnbmgpa2m5_i[] = {0u, 1u};
const uint32_t gm_tplr9ocl0upgsti_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplrfd6gt4ivckl_i[] = {0u, 1u};
const uint32_t gm_tplsjufktgf4o1v_i[] = {0u};
const uint32_t gm_tplso3hs27fd4l4_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplsrms2036pbmr_i[] = {0u, 1u};
const uint32_t gm_tplsthb0beh35ts_i[] = {0u, 1u};
const uint32_t gm_tplt7tm5142l0mh_i[] = {0u, 1u};
const uint32_t gm_tpltntsi389cfqq_i[] = {0u, 1u};
const uint32_t gm_tpltt9gd20e1v7c_i[] = {0u};
const uint32_t gm_tpltvrl7dp7h9m1_i[] = {0u, 1u, 2u};
const uint32_t gm_tplu0h8mqm004jg_i[] = {0u};
const uint32_t gm_tplu7gkm8brh8s9_i[] = {0u};
const uint32_t gm_tplue5m5sk8b446_i[] = {0u, 1u};
const uint32_t gm_tplvbcfr0k6nmhv_i[] = {0u, 1u};
const uint32_t gm_tplvpehcchgo971_i[] = {0u};
const uint8_t gm_c0kusmujroj[11] __attribute__((aligned(1))) = {103,109,95,98,117,102,95,102,114,101,101};
const uint8_t gm_c1raaavlpm2[10] __attribute__((aligned(1))) = {115,101,108,101,99,116,95,110,116,104};
const uint8_t gm_c2epg969h47[10] __attribute__((aligned(1))) = {103,109,95,104,98,95,102,105,110,100};
const uint8_t gm_c3cqogkkf9j[24] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,116,111,109,105,99,95,115,116,111,114,101,95,112,116,114};
const uint8_t gm_c3d8jcfsnkq[70] __attribute__((aligned(1))) = {97,32,118,97,114,105,97,98,108,101,32,100,101,99,108,97,114,101,100,32,119,105,116,104,32,96,58,61,96,32,116,104,97,116,32,105,115,32,110,101,118,101,114,32,97,115,115,105,103,110,101,100,44,32,115,111,32,96,58,58,96,32,119,111,117,108,100,32,100,111};
const uint8_t gm_c3dp4bqluig[18] __attribute__((aligned(1))) = {103,109,95,102,115,95,115,101,116,95,109,111,100,105,102,105,101,100};
const uint8_t gm_c424ee56lh7[16] __attribute__((aligned(1))) = {103,109,95,102,115,95,110,101,120,116,95,101,110,116,114,121};
const uint8_t gm_c43le3enhbn[4] __attribute__((aligned(1))) = {108,111,110,103};
const uint8_t gm_c48ipuo8vmf[14] __attribute__((aligned(1))) = {103,109,95,112,111,115,105,120,95,115,112,97,119,110};
const uint8_t gm_c4ubmrpfh4t[7] __attribute__((aligned(1))) = {103,109,95,119,100,105,114};
const uint8_t gm_c5bj8e9l5cd[23] __attribute__((aligned(1))) = {110,101,101,100,108,101,115,115,45,101,109,98,101,100,100,101,100,45,102,105,101,108,100};
const uint8_t gm_c5d5dpaoamk[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,104,101,97,112,95,112,97,114,116};
const uint8_t gm_c5gnvho9b55[9] __attribute__((aligned(1))) = {103,109,95,99,104,101,99,107,115};
const uint8_t gm_c5vp9usq9ge[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c6m8tnj6ja2[3] __attribute__((aligned(1))) = {10,125,10};
const uint8_t gm_c7eeuhrqkm5[6] __attribute__((aligned(1))) = {114,97,119,112,116,114};
const uint8_t gm_c7jg7fig0r2[2] __attribute__((aligned(1))) = {70,115};
const uint8_t gm_c7jprn4g843[15] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,99,104,117,110,107,115};
const uint8_t gm_c80p5mhi0ok[19] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,121,110,99,104,114,111,110,105,122,101};
const uint8_t gm_c866866ffqn[5] __attribute__((aligned(1))) = {115,105,110,99,101};
const uint8_t gm_c8je55vlhur[2] __attribute__((aligned(1))) = {102,110};
const uint8_t gm_c94f79219o3[15] __attribute__((aligned(1))) = {99,104,101,99,107,32,98,117,105,108,100,32,114,117,110};
const uint8_t gm_c9iphsls2hj[13] __attribute__((aligned(1))) = {103,109,95,112,114,111,99,95,119,114,105,116,101};
const uint8_t gm_c9j710of7ks[5] __attribute__((aligned(1))) = {112,114,105,110,116};
const uint8_t gm_cacj17ag0b7[10] __attribute__((aligned(1))) = {103,109,95,101,110,118,95,99,109,112};
const uint8_t gm_cb3qhlsrklq[6] __attribute__((aligned(1))) = {116,114,105,112,108,101};
const uint8_t gm_cb4lj9n3a3k[13] __attribute__((aligned(1))) = {103,109,95,99,108,111,99,107,95,119,97,108,108};
const uint8_t gm_cb60tlkkq8o[152] __attribute__((aligned(8))) = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
const uint8_t gm_cbn861ibr84[7] __attribute__((aligned(1))) = {103,109,95,107,105,110,100};
const uint8_t gm_cbtper857fo[17] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,101,110,117,109,101,114,97,116,101};
const uint8_t gm_ccln5rkhiat[4] __attribute__((aligned(1))) = {116,114,117,101};
const uint8_t gm_cco062q8kvm[8] __attribute__((aligned(1))) = {103,109,95,102,117,116,101,120};
const uint8_t gm_cd12rt6844u[18] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,98,97,116,99,104,95,102,114,101,101};
const uint8_t gm_cd7daps8pg4[15] __attribute__((aligned(1))) = {103,109,95,119,97,115,105,95,114,117,110,110,105,110,103};
const uint8_t gm_cd9mm471scg[5] __attribute__((aligned(1))) = {69,110,117,109,115};
const uint8_t gm_cdmg1tph9ts[4] __attribute__((aligned(1))) = {97,117,116,111};
const uint8_t gm_cdvqet46qb2[2005] __attribute__((aligned(1))) = {117,115,97,103,101,58,32,103,97,109,109,97,32,60,99,111,109,109,97,110,100,62,32,91,111,112,116,105,111,110,115,93,32,60,102,105,108,101,62,10,10,99,111,109,109,97,110,100,115,58,10,32,32,108,101,120,32,32,32,32,32,112,114,105,110,116,32,116,104,101,32,116,111,107,101,110,115,32,111,102,32,115,111,117,114,99,101,32,102,105,108,101,115,10,32,32,112,97,114,115,101,32,32,32,99,104,101,99,107,32,116,104,101,32,115,121,110,116,97,120,32,111,102,32,115,111,117,114,99,101,32,102,105,108,101,115,32,40,45,45,100,117,109,112,32,112,114,105,110,116,115,32,116,104,101,32,115,121,110,116,97,120,32,116,114,101,101,41,10,32,32,109,111,100,117,108,101,115,32,108,111,97,100,32,97,32,112,114,111,103,114,97,109,39,115,32,109,111,100,117,108,101,115,32,119,105,116,104,111,117,116,32,99,104,101,99,107,105,110,103,32,116,104,101,109,32,97,110,100,32,112,114,105,110,116,32,116,104,101,32,109,111,100,117,108,101,32,103,114,97,112,104,10,32,32,100,101,99,108,115,32,32,32,114,101,115,111,108,118,101,32,97,32,112,114,111,103,114,97,109,39,115,32,100,101,99,108,97,114,97,116,105,111,110,115,32,119,105,116,104,111,117,116,32,99,104,101,99,107,105,110,103,32,98,111,100,105,101,115,32,97,110,100,32,112,114,105,110,116,32,116,104,101,109,10,32,32,116,105,114,32,32,32,32,32,99,104,101,99,107,32,97,32,112,114,111,103,114,97,109,32,97,110,100,32,112,114,105,110,116,32,116,104,101,32,116,121,112,101,100,32,112,114,111,103,114,97,109,32,116,104,101,32,99,104,101,99,107,101,114,32,112,114,111,100,117,99,101,115,10,32,32,108,105,114,32,32,32,32,32,99,104,101,99,107,32,97,32,112,114,111,103,114,97,109,32,97,110,100,32,112,114,105,110,116,32,105,116,115,32,102,117,110,99,116,105,111,110,115,32,108,111,119,101,114,101,100,32,102,111,114,32,116,104,101,32,98,97,99,107,32,101,110,100,115,32,40,76,73,82,41,10,32,32,99,104,101,99,107,32,32,32,116,121,112,101,45,99,104,101,99,107,32,97,32,112,114,111,103,114,97,109,32,40,97,32,46,103,109,32,102,105,108,101,32,111,114,32,97,32,109,111,100,117,108,101,32,100,105,114,101,99,116,111,114,121,41,10,32,32,100,111,99,32,32,32,32,32,119,114,105,116,101,32,116,104,101,32,65,80,73,32,100,111,99,117,109,101,110,116,97,116,105,111,110,32,111,102,32,97,32,109,111,100,117,108,101,32,97,115,32,77,97,114,107,100,111,119,110,32,111,114,32,72,84,77,76,32,40,103,97,109,109,97,32,100,111,99,32,45,45,104,101,108,112,41,10,32,32,108,105,110,116,32,32,32,32,99,104,101,99,107,32,97,32,112,97,99,107,97,103,101,32,119,105,116,104,32,105,116,115,32,116,101,115,116,115,32,97,110,100,32,114,101,112,111,114,116,32,116,104,101,32,102,105,110,100,105,110,103,115,32,111,102,32,116,104,101,32,108,105,110,116,32,114,117,108,101,115,10,32,32,102,105,120,32,32,32,32,32,99,104,101,99,107,32,97,32,112,114,111,103,114,97,109,32,97,110,100,32,97,112,112,108,121,32,116,104,101,32,102,105,120,101,115,32,105,116,115,32,100,105,97,103,110,111,115,116,105,99,115,32,115,117,103,103,101,115,116,10,32,32,98,117,105,108,100,32,32,32,99,111,109,112,105,108,101,32,97,32,112,114,111,103,114,97,109,32,116,111,32,97,32,110,97,116,105,118,101,32,101,120,101,99,117,116,97,98,108,101,32,118,105,97,32,116,104,101,32,115,121,115,116,101,109,32,67,32,99,111,109,112,105,108,101,114,10,32,32,114,117,110,32,32,32,32,32,99,111,109,112,105,108,101,32,97,32,112,114,111,103,114,97,109,32,118,105,97,32,67,32,97,110,100,32,114,117,110,32,105,116,44,32,111,114,32,114,117,110,32,105,116,32,105,110,32,116,104,101,32,105,110,116,101,114,112,114,101,116,101,114,32,40,45,45,98,97,99,107,101,110,100,61,105,110,116,101,114,112,41,59,10,32,32,32,32,32,32,32,32,32,32,97,114,103,117,109,101,110,116,115,32,97,102,116,101,114,32,116,104,101,32,102,105,108,101,32,103,111,32,116,111,32,116,104,101,32,112,114,111,103,114,97,109,10,32,32,116,101,115,116,32,32,32,32,114,117,110,32,116,104,101,32,116,101,115,116,32,100,101,99,108,97,114,97,116,105,111,110,115,32,111,102,32,97,32,109,111,100,117,108,101,32,97,110,100,32,111,102,32,116,104,101,32,109,111,100,117,108,101,115,32,111,102,32,105,116,115,32,112,97,99,107,97,103,101,10,32,32,32,32,32,32,32,32,32,32,116,104,97,116,32,105,116,32,105,109,112,111,114,116,115,44,32,99,111,109,112,105,108,101,100,32,105,110,116,111,32,111,110,101,32,101,120,101,99,117,116,97,98,108,101,32,118,105,97,32,67,10,32,32,98,101,110,99,104,32,32,32,114,117,110,32,116,104,101,32,98,101,110,99,104,32,100,101,99,108,97,114,97,116,105,111,110,115,32,116,104,101,32,115,97,109,101,32,119,97,121,32,97,110,100,32,114,101,112,111,114,116,32,116,104,101,32,116,105,109,101,32,112,101,114,32,114,117,110,10,32,32,32,32,32,32,32,32,32,32,40,99,111,109,112,105,108,101,100,32,105,110,32,102,97,115,116,32,109,111,100,101,32,117,110,108,101,115,115,32,45,45,109,111,100,101,32,105,115,32,103,105,118,101,110,41,10,32,32,110,101,119,44,32,105,110,105,116,44,32,102,101,116,99,104,44,32,117,112,100,97,116,101,44,32,97,100,100,44,32,114,101,109,111,118,101,44,32,99,97,99,104,101,10,32,32,32,32,32,32,32,32,32,32,116,104,101,32,112,97,99,107,97,103,101,32,109,97,110,97,103,101,114,32,40,103,97,109,109,97,32,104,101,108,112,41,10,32,32,102,109,116,32,32,32,32,32,102,111,114,109,97,116,32,115,111,117,114,99,101,32,102,105,108,101,115,32,105,110,32,112,108,97,99,101,58,32,103,97,109,109,97,32,102,109,116,32,91,45,45,99,104,101,99,107,93,32,60,102,105,108,101,32,111,114,32,100,105,114,101,99,116,111,114,121,62,46,46,46,32,40,34,45,34,32,102,105,108,116,101,114,115,32,115,116,100,105,110,32,116,111,32,115,116,100,111,117,116,41,10,32,32,114,101,112,108,32,32,32,32,105,110,116,101,114,97,99,116,105,118,101,32,114,101,97,100,45,101,118,97,108,45,112,114,105,110,116,32,108,111,111,112,32,111,110,32,116,104,101,32,105,110,116,101,114,112,114,101,116,101,114,58,32,103,97,109,109,97,32,114,101,112,108,32,91,45,45,113,117,105,101,116,93,32,91,102,105,108,101,93,10,32,32,32,32,32,32,32,32,32,32,40,108,111,97,100,115,32,116,104,101,32,102,105,108,101,39,115,32,100,101,99,108,97,114,97,116,105,111,110,115,41,10,32,32,108,115,112,32,32,32,32,32,114,117,110,32,116,104,101,32,108,97,110,103,117,97,103,101,32,115,101,114,118,101,114,32,111,110,32,115,116,97,110,100,97,114,100,32,105,110,112,117,116,32,97,110,100,32,111,117,116,112,117,116,10,32,32,112,114,105,109,101,114,32,32,112,114,105,110,116,32,97,32,99,111,109,112,97,99,116,32,108,97,110,103,117,97,103,101,32,97,110,100,32,116,111,111,108,32,114,101,102,101,114,101,110,99,101,32,102,111,114,32,99,111,100,105,110,103,32,97,103,101,110,116,115,10,32,32,115,112,101,99,32,32,32,32,112,114,105,110,116,32,116,104,101,32,108,97,110,103,117,97,103,101,32,115,112,101,99,105,102,105,99,97,116,105,111,110,39,115,32,99,111,110,116,101,110,116,115,44,32,97,32,115,101,99,116,105,111,110,32,40,103,97,109,109,97,32,115,112,101,99,32,49,50,46,51,41,44,32,111,114,10,32,32,32,32,32,32,32,32,32,32,116,104,101,32,108,105,110,101,115,32,116,104,97,116,32,99,111,110,116,97,105,110,32,97,32,116,101,120,116,32,40,103,97,109,109,97,32,115,112,101,99,32,45,45,115,101,97,114,99,104,32,84,69,88,84,41,10,32,32,104,101,108,112,32,32,32,32,112,114,105,110,116,32,116,104,105,115,32,109,101,115,115,97,103,101,10,32,32,118,101,114,115,105,111,110,32,112,114,105,110,116,32,116,104,101,32,99,111,109,112,105,108,101,114,32,118,101,114,115,105,111,110,10,10,111,112,116,105,111,110,115,58,10};
const uint8_t gm_ces6fgg0cv3[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,117,120,95,102,114,101,101};
const uint8_t gm_cesopfmvbio[12] __attribute__((aligned(1))) = {103,109,95,104,101,97,112,95,102,114,101,101};
const uint8_t gm_cf36eeqbs3g[49] __attribute__((aligned(1))) = {35,100,101,102,105,110,101,32,71,77,95,82,84,95,83,69,80,65,82,65,84,69,32,49,10,35,100,101,102,105,110,101,32,71,77,95,82,84,95,80,82,79,71,82,65,77,32,49,10};
const uint8_t gm_cfl6qoievuv[20] __attribute__((aligned(1))) = {71,73,84,95,79,66,74,69,67,84,95,68,73,82,69,67,84,79,82,89};
const uint8_t gm_cfqivb53385[17] __attribute__((aligned(1))) = {103,109,95,119,105,116,104,95,101,120,116,101,110,115,105,111,110};
const uint8_t gm_cfrlu86gp47[6] __attribute__((aligned(1))) = {45,45,100,117,109,112};
const uint8_t gm_cfrmv39c8o8[5] __attribute__((aligned(1))) = {109,105,110,117,115};
const uint8_t gm_cg59ak5330k[6] __attribute__((aligned(1))) = {115,105,122,101,95,116};
const uint8_t gm_cgirn24ed2c[14] __attribute__((aligned(1))) = {103,109,95,112,114,111,99,95,108,97,117,110,99,104};
const uint8_t gm_ch67n353dt1[7] __attribute__((aligned(1))) = {103,109,95,102,105,110,100};
const uint8_t gm_chilp0vdgae[9] __attribute__((aligned(1))) = {103,109,95,99,108,95,101,110,100};
const uint8_t gm_chsnc6dou61[8] __attribute__((aligned(1))) = {99,111,110,116,105,110,117,101};
const uint8_t gm_ci2bsuuehi1[10] __attribute__((aligned(1))) = {103,109,95,100,105,114,95,112,117,116};
const uint8_t gm_cicb9ras0qv[18] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,111,119,110,95,115,116,97,99,107};
const uint8_t gm_cie17hi13a7[4] __attribute__((aligned(1))) = {98,105,116,115};
const uint8_t gm_cikd8t8lnf8[12] __attribute__((aligned(1))) = {103,109,95,97,116,97,103,95,102,105,110,100};
const uint8_t gm_cjf2gvuseof[9] __attribute__((aligned(1))) = {99,111,112,121,95,102,114,111,109};
const uint8_t gm_cjnbk2fbr2e[8] __attribute__((aligned(1))) = {70,105,108,101,73,110,102,111};
const uint8_t gm_ck9qpls5vrv[9] __attribute__((aligned(1))) = {105,115,95,115,111,114,116,101,100};
const uint8_t gm_ckd0qcgkqo7[10] __attribute__((aligned(1))) = {103,109,95,118,97,114,105,97,110,116};
const uint8_t gm_ckl58ng162d[11] __attribute__((aligned(1))) = {103,109,95,115,121,115,95,114,101,97,100};
const uint8_t gm_ckn1choh3ui[25] __attribute__((aligned(1))) = {98,117,105,108,100,32,114,117,110,32,116,101,115,116,32,98,101,110,99,104,32,114,101,112,108};
const uint8_t gm_cl3ie33v28f[13] __attribute__((aligned(1))) = {112,114,101,102,101,114,45,111,114,45,97,110,100};
const uint8_t gm_cl8hovnsi4r[23] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,116,111,109,105,99,95,108,111,97,100,95,112,116,114};
const uint8_t gm_cljjq32ls15[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,117,110,108,101,110,116};
const uint8_t gm_cm28q1m1sc8[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,115,116,114,95,108,101,110};
const uint8_t gm_cmb1h2b437i[32] __attribute__((aligned(1))) = {71,73,84,95,65,76,84,69,82,78,65,84,69,95,79,66,74,69,67,84,95,68,73,82,69,67,84,79,82,73,69,83};
const uint8_t gm_cmrccheoa4g[15] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,100,101,102,97,117,108,116};
const uint8_t gm_cn310b14djj[5] __attribute__((aligned(1))) = {103,109,95,99,108};
const uint8_t gm_cnh2d0nosf9[2] __attribute__((aligned(1))) = {97,110};
const uint8_t gm_cnhi7dssba7[67] __attribute__((aligned(1))) = {96,114,101,116,117,114,110,32,118,96,32,97,116,32,116,104,101,32,101,110,100,32,111,102,32,97,32,102,117,110,99,116,105,111,110,44,32,119,104,105,99,104,32,101,110,100,115,32,119,105,116,104,32,96,118,96,32,119,105,116,104,111,117,116,32,105,116};
const uint8_t gm_cnhrauogfog[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,114,101,101,95,105,100,120};
const uint8_t gm_cnlq7csqqrf[1] __attribute__((aligned(8))) = {0};
const uint8_t gm_cnq0djcpaes[4] __attribute__((aligned(1))) = {110,97,109,101};
const uint8_t gm_cpecumkt52i[21] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,118,105,101,119,95,108,111,97,100,95,112,116,114};
const uint8_t gm_cpg09psakre[21] __attribute__((aligned(1))) = {45,45,97,108,108,111,119,32,45,45,119,97,114,110,32,45,45,100,101,110,121};
const uint8_t gm_cpgkkof10tf[8] __attribute__((aligned(1))) = {70,105,108,101,75,105,110,100};
const uint8_t gm_cpmbjagmtam[11] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,105,110,105,116};
const uint8_t gm_cqghk0mki30[43] __attribute__((aligned(1))) = {112,114,105,110,116,32,104,111,119,32,108,111,110,103,32,101,97,99,104,32,116,101,115,116,32,116,111,111,107,32,97,110,100,32,116,104,101,32,116,111,116,97,108};
const uint8_t gm_crbh1vua48e[3] __attribute__((aligned(1))) = {105,49,54};
const uint8_t gm_crkhlcu8o6e[14] __attribute__((aligned(1))) = {103,109,95,116,104,114,101,97,100,95,106,111,105,110};
const uint8_t gm_cs6huovr9du[46] __attribute__((aligned(1))) = {97,110,32,105,109,112,111,114,116,32,116,104,97,116,32,110,111,116,104,105,110,103,32,105,110,32,105,116,115,32,109,111,100,117,108,101,32,114,101,102,101,114,115,32,116,111};
const uint8_t gm_csli7qdg0uk[7] __attribute__((aligned(1))) = {103,109,95,115,112,116,114};
const uint8_t gm_csugnm93cnb[6] __attribute__((aligned(1))) = {105,109,112,111,114,116};
const uint8_t gm_ct1u4118g6b[18] __attribute__((aligned(1))) = {103,109,95,114,117,110,95,109,97,105,110,95,102,105,98,101,114,115};
const uint8_t gm_cu2unpvj75n[20] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,115,121,110,99,95,111,98,106};
const uint8_t gm_cud9gggeslo[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,119,111,114,100,115};
const uint8_t gm_cul3e2cnjhd[13] __attribute__((aligned(1))) = {103,97,109,109,97,45,98,101,110,99,104,58,32};
const uint8_t gm_cung1lh2p91[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,104,101,97,112,95,114,101,109,97,112};
const uint8_t gm_cuv09j9r1q6[22] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,108,111,119,95,115,116,111,114,101,95,112,116,114};
const uint8_t gm_cv0he7cs43q[14] __attribute__((aligned(1))) = {103,109,95,115,116,97,99,107,95,108,105,109,105,116};
const uint8_t gm_cvnr64c3pok[23] __attribute__((aligned(1))) = {103,109,95,97,115,121,110,99,105,102,121,95,115,116,111,112,95,114,101,119,105,110,100};
const uint8_t gm_cvsnfge83gk[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,114,97,109,101,95,99,97,112};
const uint8_t gm_s01fuch54uo3k[11] = "return {};";
const uint8_t gm_s02ru83e3fffc[3] = ">=";
const uint8_t gm_s05c73jqfofl4[10] = ".cap, 1})";
const uint8_t gm_s07iqjq52hems[5] = "==> ";
const uint8_t gm_s0886ibkvne07[52] = "a `@write` sink is a `fn(bytes: []const u8)`, not `";
const uint8_t gm_s0ajsem4h8nft[58] = "` can reach the end of its body without returning a value";
const uint8_t gm_s0aneu91t6tns[27] = "gm_trap_bytes({}, {}, {});";
const uint8_t gm_s0d8prec7uqsp[12] = " |\012{} | {}\012";
const uint8_t gm_s0dggtblbl7jq[30] = "this operator at compile time";
const uint8_t gm_s0e76rd0o4f53[26] = "((uint64_t)({}) <= {}ULL)";
const uint8_t gm_s0g8veu8021ch[3] = "\\b";
const uint8_t gm_s0i05enq0tmg0[44] = "{} has an unknown key `{}` (known keys: {})";
const uint8_t gm_s0iqiubfm7e7e[7] = "string";
const uint8_t gm_s0j9p1q607a2j[4] = "F64";
const uint8_t gm_s0l75mf1mte37[70] = " a; memset(&a, 0, sizeof a);\012        gm_safe_val_store_ptr(a.b, a.c, ";
const uint8_t gm_s0lfqktv89fgs[61] = "`, which may free or move the memory it points into (\302\24715.7)";
const uint8_t gm_s0of5gcf1i7ic[29] = "unknown `cache` subcommand `";
const uint8_t gm_s0r71f5repum2[21] = "unsupported source `";
const uint8_t gm_s0rme3mhdbdsd[13] = " gm_gr;\012    ";
const uint8_t gm_s0rru461jb8nu[7] = "Signed";
const uint8_t gm_s0sivi9n1gpid[74] = "parameters with defaults may be followed only by parameters with defaults";
const uint8_t gm_s0thiorolmqbb[14] = "__powerpc64__";
const uint8_t gm_s0ugop4l95o1j[6] = "store";
const uint8_t gm_s104g112fsi3t[3] = "60";
const uint8_t gm_s19m2tlro6kap[45] = "`null` matches only optionals, but this is `";
const uint8_t gm_s1b2h3bb9to0f[10] = "they were";
const uint8_t gm_s1bpuqd44lur7[7] = "GM_LD(";
const uint8_t gm_s1csgs22c4bhh[13] = "{} {{{} }};\012";
const uint8_t gm_s1de3v91lp97g[106] = "a function pointer type with a calling convention other than C must have effects at most `{Sys}` (\302\24719.2)";
const uint8_t gm_s1ft2nrvnhcbp[10] = "trap_hook";
const uint8_t gm_s1h6moflekgjg[15] = "cannot read {}";
const uint8_t gm_s1i6nhfib8r9u[11] = "unclosed `";
const uint8_t gm_s1j5pceke7iuk[5] = "secs";
const uint8_t gm_s1npdmp5jibd9[94] = "uintptr_t cn{} = {}; if (cn{} != 0) gm_safe_memmove({}, {}, gm_safe_bytes(cn{}, {}), {}, {});";
const uint8_t gm_s1o7nhldolqsg[10] = "path = {}";
const uint8_t gm_s1oiqt105ulvb[20] = "GM_NOINLINE static ";
const uint8_t gm_s1olfuo31ml9r[64] = "a spread passes the rest arguments only on its own: `f(a, ..t)`";
const uint8_t gm_s1ummgt1d548m[12] = "this offset";
const uint8_t gm_s1vcu5tk6vbma[67] = "` has no methods; `a[..]` is a slice of its elements, which has `.";
const uint8_t gm_s227dnd7n32vg[12] = "includeText";
const uint8_t gm_s25tpihkedo40[12] = " *volatile ";
const uint8_t gm_s26c80h2pm6a7[26] = "rotation of a non-integer";
const uint8_t gm_s27qdg2qrqsr9[25] = "booleans are not ordered";
const uint8_t gm_s28ggq4c4bg4u[32] = "((unsigned __int128)({}) <= {})";
const uint8_t gm_s2ao0ve9u4e6q[43] = "    uintptr_t na = GM_LD(uintptr_t, a.p + ";
const uint8_t gm_s2aov9df7ef50[53] = "`!p` matches the error of a result, but this is `{}`";
const uint8_t gm_s2bo5kbkkvas2[11] = "global {}\012";
const uint8_t gm_s2bp4nvcgkqlc[13] = "-fuse-ld=lld";
const uint8_t gm_s2c24uim36k06[36] = "cannot find the module directory {}";
const uint8_t gm_s2ct6k0fls3pb[12] = "__aarch64__";
const uint8_t gm_s2f3c99unt0e2[10] = "punct {}\012";
const uint8_t gm_s2f5ea3l0ep8h[9] = "elements";
const uint8_t gm_s2ha7brjf2gmp[7] = ") & 1)";
const uint8_t gm_s2jlhlq33qoal[12] = "write it: `";
const uint8_t gm_s2kg2oqqdqf2r[23] = "unknown lint rule `{}`";
const uint8_t gm_s2kg96lb0hss7[28] = "static const gm_tmpl_piece ";
const uint8_t gm_s2l500n2vri8f[77] = "cannot rename `{}` to `{}`: it would hide the declaration `{}` of the module";
const uint8_t gm_s2nmq6ak9nl9d[5] = "'\\''";
const uint8_t gm_s2s14jtsb4380[21] = "%{} is written twice";
const uint8_t gm_s2sodn6uclrlt[63] = "this writes to a function whose target is not known statically";
const uint8_t gm_s2t76n49oig9f[52] = "gm_safe_frame_cap *gm_cap_mark = gm_safe_stack_top;";
const uint8_t gm_s2urait735ofq[5] = " :: ";
const uint8_t gm_s302tqgcs0oai[49] = "static __attribute__((aligned(4))) {}{} {}_c({})";
const uint8_t gm_s3123vvv2kgff[20] = "hoist_iterator_call";
const uint8_t gm_s34sbia23trj3[3] = " [";
const uint8_t gm_s35u3nlsc2qa0[27] = "` in the first alternative";
const uint8_t gm_s38jl7kelm73v[19] = "` takes one `bool`";
const uint8_t gm_s39bdeo03pq18[9] = " #align(";
const uint8_t gm_s3d3pns6au9om[61] = "` needs a `path = \"\342\200\246\"`, a `git = \"\342\200\246\"` or a `url = \"\342\200\246\"`";
const uint8_t gm_s3f8u490f8neh[31] = "gm_node *{} = gm_find({}, {});";
const uint8_t gm_s3gnqv0up712m[61] = "internal error: `abs_diff` of a value that is not an integer";
const uint8_t gm_s3kumt3nslbnp[9] = "match : ";
const uint8_t gm_s3m5ql5voef28[6] = "{}.{}";
const uint8_t gm_s3ml7p21f55q7[14] = "shift amount ";
const uint8_t gm_s3ng5nguvd452[5] = "Rotl";
const uint8_t gm_s3nnnhoq632g4[14] = "gm_run_export";
const uint8_t gm_s3pj34lce6rqp[10] = "gm_b{}_{}";
const uint8_t gm_s3plkb3in5251[9] = "memcpy(&";
const uint8_t gm_s3s50a53ci7rk[7] = "is-not";
const uint8_t gm_s433110cvrv0u[5] = "repo";
const uint8_t gm_s44unipo34g8t[20] = "{} (finished in {})";
const uint8_t gm_s4bv7heri08lj[24] = "unsupported source `{}`";
const uint8_t gm_s4c7f91rnr4b5[7] = "gm_h{}";
const uint8_t gm_s4h6hphsrrhvo[14] = "` given twice";
const uint8_t gm_s4kkkhvf6hmku[30] = "GM_LD({}, (uint8_t *){} + {})";
const uint8_t gm_s4mghosb8ogmj[56] = "variant `{}` has a payload; write `.{}(_)` to ignore it";
const uint8_t gm_s4oil3epcv041[3] = "`@";
const uint8_t gm_s4ujp5fsfjtut[8] = "evok \077 ";
const uint8_t gm_s4v9747a9b85a[11] = "let-tuple ";
const uint8_t gm_s50b6ntdra4ac[51] = "expected `]]` after the name of an array of tables";
const uint8_t gm_s50qkjucptpgl[8] = "gm_clz(";
const uint8_t gm_s51jnn7biksj8[68] = "no other module uses it, and other packages do not import a program";
const uint8_t gm_s52hm3rkbnj6g[71] = "`{}` has a length that is a compile-time parameter; fill it: `{}(..x)`";
const uint8_t gm_s52ntohgadejq[12] = "unreachable";
const uint8_t gm_s52od60hi0cpi[21] = "` can only be called";
const uint8_t gm_s541gi95epov5[25] = "a variant name after `.`";
const uint8_t gm_s542rn9shphg8[16] = "` is never used";
const uint8_t gm_s55ncecttah5f[69] = ") - 1)) != 0) gm_trap(\"allocation alignment is not a power of two\", ";
const uint8_t gm_s57rgvjb5mj5a[8] = "MaskAll";
const uint8_t gm_s5a6hd5ouael9[37] = "(unsigned __int128)({})GM_LD({}, {})";
const uint8_t gm_s5detsdj9r6dm[25] = "connection reset by peer";
const uint8_t gm_s5g0cpgo64peg[104] = " exists and was not generated by gamma, so it is not overwritten; choose another output name with `-o`\012";
const uint8_t gm_s5ie9tn1qnf6v[9] = "{} = {};";
const uint8_t gm_s5iqbpk190ist[14] = "assigning to ";
const uint8_t gm_s5k0vuc678fh1[8] = "EnvExit";
const uint8_t gm_s5rf946siff22[29] = "));\012    } else {\012        (((";
const uint8_t gm_s62npeoe57a9h[12] = "GM_CAP_FUNC";
const uint8_t gm_s677r76pa1oks[7] = "const ";
const uint8_t gm_s67lg9pjq86ie[55] = "struct patterns name their fields: `S(field: pattern)`";
const uint8_t gm_s68uiiatavvqh[18] = "part of the cycle";
const uint8_t gm_s6aq8jknpl0n5[27] = "/* ---- generated ---- */\012";
const uint8_t gm_s6clc0pmaeksj[18] = "unknown package `";
const uint8_t gm_s6cqm29rvps01[94] = "`and` cannot chain a result with an optional; convert it first: `x or !e` (\302\24710.4); this is `";
const uint8_t gm_s6jlko9gsl7im[26] = "] __attribute__((aligned(";
const uint8_t gm_s6kdp6nkaj7o9[12] = "--work-tree";
const uint8_t gm_s6m88j5u3flig[6] = "place";
const uint8_t gm_s6mvc5jp4o5mi[30] = "), nb = GM_LD(uintptr_t, b + ";
const uint8_t gm_s6n2mkqhnsjpk[10] = "` names `";
const uint8_t gm_s6n54ifc6n4r8[13] = "    return (";
const uint8_t gm_s6pb2ldmg3it9[10] = "AGENTS.md";
const uint8_t gm_s6pe06l7iops0[5] = " on ";
const uint8_t gm_s6qbnfe2f321h[4] = "Pow";
const uint8_t gm_s6sdj2gjsdah5[18] = "GM_INT_TO_PTR({})";
const uint8_t gm_s6tdh0p5an5le[51] = "an `@asm` constraint must be a compile-time string";
const uint8_t gm_s6tn8kl12f5ru[27] = "{} are not ordered (\302\2477.5)";
const uint8_t gm_s6unagr666v56[22] = "compiler/interp/bc.gm";
const uint8_t gm_s72tasmt4pg49[26] = " elements, but 1 is given";
const uint8_t gm_s73f72842a67m[45] = "`{}` applies to {}, not to the lanes of `{}`";
const uint8_t gm_s75gqsar0656b[50] = "a float literal cannot have the integer type `{}`";
const uint8_t gm_s76hg0po5usup[9] = "        ";
const uint8_t gm_s76i2uidi0pjj[54] = "internal error: a `never` expression produced a value";
const uint8_t gm_s77ek30pr0obt[70] = "` is not a first-class type, so it cannot be a type argument (\302\24716.1)";
const uint8_t gm_s78m6s8sukfpa[13] = "` has both `";
const uint8_t gm_s799mjibj8396[10] = "run_bench";
const uint8_t gm_s7d1d0uk71q3u[19] = "` has no variant `";
const uint8_t gm_s7fv5tf6qbjpq[14] = "gamma-spec.md";
const uint8_t gm_s7ifc1fku673p[5] = "gm_g";
const uint8_t gm_s7k8f7o7360hv[7] = " in {}";
const uint8_t gm_s7kegmslujo7o[14] = "{}->text[k{}]";
const uint8_t gm_s7nnecs6i9eki[41] = ": No such file or directory (os error 2)";
const uint8_t gm_s7o7e6piqr3hn[14] = "system_output";
const uint8_t gm_s7r1917rmmif7[21] = "gamma: cannot write ";
const uint8_t gm_s7ri8monh3c4h[8] = "env_var";
const uint8_t gm_s7st0fkehmujt[69] = "` cannot be inlined at every call site: it can call itself (\302\24711.10)";
const uint8_t gm_s7tgpca9g8npn[11] = "(double){}";
const uint8_t gm_s7unnudd0kkri[14] = "documentation";
const uint8_t gm_s7uql3407tind[10] = "is_finite";
const uint8_t gm_s81r46mpa8ra9[29] = "const uint8_t *v, uint64_t h";
const uint8_t gm_s846hbv2ad5li[17] = "unreachable code";
const uint8_t gm_s86s8nstj5qij[54] = "`{}` is a reserved type name and cannot be redeclared";
const uint8_t gm_s8abg3vemofr6[4] = "` (";
const uint8_t gm_s8e8ocemetg0f[41] = "for (size_t i{} = 0; i{} < {}; i{}++) {{";
const uint8_t gm_s8f0u3tjempi4[53] = "`#` (the base prefix) goes with `x`, `X`, `o` or `b`";
const uint8_t gm_s8gtcifve79ai[9] = "align-of";
const uint8_t gm_s8hh4pp2rpnlj[43] = "GM_STACK_CHECK_SHALLOW(&F, GM_TEMP_BYTES);";
const uint8_t gm_s8ivf1umlv72j[42] = "static const gm_variant {}_v[] = {{{}}};\012";
const uint8_t gm_s8o02uqif44j4[112] = "    for (uintptr_t i = 0; i < n; i++) if (!{}(gm_sview_at(va, i * {}), gm_sview_at(vb, i * {}))) return false;\012";
const uint8_t gm_s8ok0gll25gsd[38] = "the key is already defined as a value";
const uint8_t gm_s8ph5bt10ogvd[10] = "sha256:{}";
const uint8_t gm_s8qs8rpj34te9[28] = "expected a numeric constant";
const uint8_t gm_s8tcfoh4csv95[21] = "possible_dead_values";
const uint8_t gm_s8tq0rdmthkth[16] = "gamma-register-";
const uint8_t gm_s8u6lv8hq3sn2[23] = "duplicate variant `{}`";
const uint8_t gm_s8ue7na9eegfa[7] = "{} {{\012";
const uint8_t gm_s91vt5u8rghg3[3] = "})";
const uint8_t gm_s920j0georape[5] = "deny";
const uint8_t gm_s948vtbtkq957[32] = "gm_poison(&F, 0xDD, sizeof F); ";
const uint8_t gm_s9646k6ls9lbt[51] = " (`--all` documents the modules below a directory)";
const uint8_t gm_s9659cpb4brmg[36] = "too many arguments: the {} takes {}";
const uint8_t gm_s98a5ud3vqhvr[85] = "); non-ASCII characters are only allowed in comments, strings and character literals";
const uint8_t gm_s99scb3gc7vkm[29] = "this use fixed the type as `";
const uint8_t gm_s9a0n41a8i82u[4] = " }\012";
const uint8_t gm_s9ab1ohnfcjkc[6] = "prog-";
const uint8_t gm_s9agk8q084c5k[8] = "fn-ref ";
const uint8_t gm_s9b8bk12k1acq[53] = "the library name as a string literal after `foreign`";
const uint8_t gm_s9cjm4ukt630q[27] = "    gm_safe_ffi_end(&gm_ff";
const uint8_t gm_s9d2uvo0cndd7[4] = "(_)";
const uint8_t gm_s9j4gjjc4pmge[41] = " bytes (`@min_stack`), but this one has ";
const uint8_t gm_s9jd8cvhje3jm[26] = "{}; `Signed` is now `Neg`";
const uint8_t gm_s9kclu2dkmivs[24] = "`; compare with a guard";
const uint8_t gm_s9qbs07c2ca5q[5] = "repl";
const uint8_t gm_s9u1dek1h1q8t[5] = "_p, ";
const uint8_t gm_s9u3cqhrfmcru[13] = "gm_write_out";
const uint8_t gm_sa09bp3uo6b22[25] = "null pointer dereference";
const uint8_t gm_sa26g0ksgdkma[10] = "cont-type";
const uint8_t gm_sa53epbg9iarq[10] = "AtomicCas";
const uint8_t gm_sa5lo120id503[26] = "vectors have no method `.";
const uint8_t gm_sa5t0l8iu2ukd[3] = "xv";
const uint8_t gm_sa6mes8ijqmmk[30] = "this compile-time union value";
const uint8_t gm_sabu5uehm65n2[22] = "static const gm_type ";
const uint8_t gm_sacmu7hr5dknu[88] = "a field cannot hold a second-class function; use a function pointer `^fn(\342\200\246)` (\302\24711.6)";
const uint8_t gm_sad9qq5tf3nqa[36] = "`_` cannot be declared at top level";
const uint8_t gm_sakkgen9m77d6[16] = " uint64_t : 64;";
const uint8_t gm_sandsuergllg3[30] = "a constraint such as `Ord(T)`";
const uint8_t gm_sank4l9pbf03j[19] = "))) return false;\012";
const uint8_t gm_sap32k6of7kh3[66] = "`#{}` goes directly before a `struct` or `union` literal (\302\24720.2)";
const uint8_t gm_sapc82vncjfoa[29] = "gm_unw.kind = GM_NONE; goto ";
const uint8_t gm_sar77rocuptb5[31] = "    gm_flush();\012    return 0;\012";
const uint8_t gm_sartclcojin4f[52] = "internal error: `@hash` seed that is not an integer";
const uint8_t gm_savi5cfvaqp3a[15] = "GM_LD(void *, ";
const uint8_t gm_savs0ep448c40[33] = "({})(({}){} {} (int)(({}) & {}))";
const uint8_t gm_sb0hvot37tl00[61] = "the element of `in` already has this type, so `{}` is enough";
const uint8_t gm_sb281auin9fds[20] = "); else gm_format(&";
const uint8_t gm_sb7685j14iksa[41] = "the function has no parameter named `{}`";
const uint8_t gm_sb7t8ia5pj1l5[19] = "#callconv(.Win64) ";
const uint8_t gm_sbaogg9p69n9f[38] = "a generic function cannot be exported";
const uint8_t gm_sbbo8a6m9u2ic[16] = ": \342\200\246` (\302\24712.7)";
const uint8_t gm_sbcjfjm1sdn3u[42] = "the `git` URL of dependency `{}` is empty";
const uint8_t gm_sbe2lidu87fed[61] = "a compile-time argument must be a constant expression, but `";
const uint8_t gm_sbfkk6vhbbtks[13] = " = (uint8_t)";
const uint8_t gm_sbh7smhjots7v[9] = "float {}";
const uint8_t gm_sbhb8tp17a257[33] = "int64_t ts{} = gm_term_size({});";
const uint8_t gm_sblrthn9kdt6r[68] = "bool evok = gm_env_var((const uint8_t *)np{}.ptr, nn{}, &ev, &evn);";
const uint8_t gm_sbol12a8gjr17[9] = "<iter{}>";
const uint8_t gm_sbsmevjmneb3d[55] = "`{}` does not exist on a freestanding target (\302\2473.7.1)";
const uint8_t gm_sbtpqmkmtr4s9[38] = "as the failure order of `@atomic_cas`";
const uint8_t gm_sc092629f9on4[15] = "pat-variant {}";
const uint8_t gm_sc0he2rgu6a2c[40] = "gm_sptr sp{} = {}; uintptr_t sn{} = {};";
const uint8_t gm_sc0i66qc606nr[13] = "#simd [4]f32";
const uint8_t gm_sc24ftfhihd1h[4] = "Shr";
const uint8_t gm_sc30ktgbs45q0[4] = "ok(";
const uint8_t gm_sc6uqn3rvm1p8[56] = "cannot spread a value of type `{}` into named arguments";
const uint8_t gm_sc7ivrb8t36mb[12] = "effects {}\012";
const uint8_t gm_sc829ikr3c206[10] = "powerpc64";
const uint8_t gm_sc8v94psr8v3s[21] = "` is private (\302\2473.3)";
const uint8_t gm_sc92utnrdaeo1[12] = "handlers {}";
const uint8_t gm_scbq2ng311vcu[18] = "positionEncodings";
const uint8_t gm_scj5t5gs5kk59[78] = "an untagged union is written `union { \342\200\246 }`, without an attribute (\302\2475.11.1)";
const uint8_t gm_scj94qm5jal95[97] = "    gm_sview vb = gm_safe_mem_view(gm_safe_val_load_ptr(b.p, b.c, b.c_len, 0), gm_safe_bytes(n, ";
const uint8_t gm_scjbu6gm2hrhf[8] = "{}.data";
const uint8_t gm_sclhssivsh27a[37] = "this compile-time evaluation calls `";
const uint8_t gm_scon5d5hl81e6[17] = "parse_struct_lit";
const uint8_t gm_scp1b2sk2nlmr[8] = "{error}";
const uint8_t gm_scp2qpf148e0h[31] = "uses the system's own handlers";
const uint8_t gm_scq4j3j3c00j6[41] = ": not the start of a live heap block of ";
const uint8_t gm_scq91tgm9lph4[6] = "Linux";
const uint8_t gm_scrjehcehrfpv[15] = "    (void)cx;\012";
const uint8_t gm_scsl23nf1o7fu[13] = "release_page";
const uint8_t gm_scu9777ipe83b[28] = "    GM_ST(uintptr_t, m.b + ";
const uint8_t gm_scvmbht29gva9[7] = "not {}";
const uint8_t gm_sd28nb0n7lqmc[13] = ", (uint64_t)";
const uint8_t gm_sd3b7a2bnmpef[25] = "reached `@unreachable()`";
const uint8_t gm_sd5hivdei6v3s[22] = "(gm_sview_at(va, i * ";
const uint8_t gm_sd7p31mtitiq9[3] = "*=";
const uint8_t gm_sda02md5lagkh[11] = "atomic_max";
const uint8_t gm_sdhjq72t0cbpl[9] = " = {0u, ";
const uint8_t gm_sdq3fc3eu3ll2[13] = "(({}){})({})";
const uint8_t gm_sdqepod4pd896[15] = "; uintptr_t sn";
const uint8_t gm_sdrrh4gk917l3[10] = "{} for {}";
const uint8_t gm_sds0tnbefk9cl[20] = ", __ATOMIC_RELAXED)";
const uint8_t gm_sdvkaj73n9goh[24] = "address space exhausted";
const uint8_t gm_se055duut4b83[32] = "cannot spread a value of type `";
const uint8_t gm_se2a9lqlhae47[22] = "gamma: cannot write `";
const uint8_t gm_se7ecnl2agot9[12] = "lower_ascii";
const uint8_t gm_se84lb2ddmuai[21] = "`fn`, `esc` or `ctl`";
const uint8_t gm_se8mq1e2gn8h6[12] = "assert-fail";
const uint8_t gm_se8us8vie9a8a[37] = "` overflows or divides by zero with ";
const uint8_t gm_sed3m6illcs0c[29] = "gm_safe_view_{}({}, {}, {}, ";
const uint8_t gm_sedqspk7o41v4[3] = "do";
const uint8_t gm_sefdscg7keghe[11] = "gm_cap_l{}";
const uint8_t gm_sefk7cselekki[3] = " v";
const uint8_t gm_sefm2qc8vf2ld[5] = "i686";
const uint8_t gm_sejhkdc432rod[11] = "); memcpy(";
const uint8_t gm_sekb1d43i0ft2[10] = "exit {}{}";
const uint8_t gm_sekmurq2ua2sf[6] = "when ";
const uint8_t gm_sel5oh1k2839e[12] = "variants = ";
const uint8_t gm_sel9g0p6nvj3i[63] = "`@heap_part` takes a pointer and a size: `@heap_part(p, size)`";
const uint8_t gm_semavgcmso3pp[33] = "the name of the foreign variable";
const uint8_t gm_sencmbgnvrve5[18] = "unknown type `{}`";
const uint8_t gm_seplhq3i7l38b[195] = "`{}` is generic, so it needs its compile-time arguments to be a function value: write `{}(\342\200\246)` with only the types and `::` values, or give a function pointer type that determines them (\302\24716.7)";
const uint8_t gm_sere4egksv3ac[103] = "` is a value: is a `,` missing after the previous arm's body\077 A line break does not end an arm (\302\2472.8)";
const uint8_t gm_sescofr8m4g3o[5] = "kc{}";
const uint8_t gm_seue7mq07v0oc[6] = "Range";
const uint8_t gm_sf0f3lvsd76jf[17] = ") gm_trap_slice(";
const uint8_t gm_sf1f5se9222sg[35] = "` cannot be called at compile time";
const uint8_t gm_sf22i79i4hbq1[7] = "))) : ";
const uint8_t gm_sf2ds7mbb8r4c[17] = "expected a value";
const uint8_t gm_sf3ii7gekd9ll[13] = "handler-decl";
const uint8_t gm_sf4ahu9mfer7v[5] = "and ";
const uint8_t gm_sf6buv3gbt82t[29] = "(unsigned __int128)({} != 0)";
const uint8_t gm_sf7i1lm4fle4a[18] = "%{} = fn-ref {}{}";
const uint8_t gm_sfa00o5gkcj29[5] = "{}_c";
const uint8_t gm_sfc28giak7be5[31] = "GM_ST({}, (uint8_t *)&{}, {});";
const uint8_t gm_sfc624hllrs4g[6] = "gm_ls";
const uint8_t gm_sfhbo1m6f9ql4[35] = "`.make(n)` makes a `#soa` slice; `";
const uint8_t gm_sfirulsohnj91[41] = "    if (!{}({}, {})) return {}({}, {});\012";
const uint8_t gm_sfjc41f66fqb2[10] = "value of ";
const uint8_t gm_sfjuf1jo6fusr[8] = "{}.rt.c";
const uint8_t gm_sfkrpkv21b1rq[4] = "%, ";
const uint8_t gm_sflee3fpg0btv[5] = "rune";
const uint8_t gm_sfll40jgr4opl[4] = "`](";
const uint8_t gm_sfmm1kh41nanh[15] = "wildcard req (";
const uint8_t gm_sfmov9pb6t5lt[14] = "numeric lanes";
const uint8_t gm_sfocmetde6c9f[26] = "gm_mix64(h, ({})[0] != 0)";
const uint8_t gm_sfpradjdtiuev[11] = "gm_sptr tp";
const uint8_t gm_sfsgd7am8l08o[26] = "compiler/manual/search.gm";
const uint8_t gm_sftj29akdpqd4[29] = "the table is already defined";
const uint8_t gm_sfu1s4a4bo4he[25] = "invalid leading zero in ";
const uint8_t gm_sg5khilhaakst[16] = "gdb_printers.py";
const uint8_t gm_sg71mqv9mtu78[33] = "), GM_LD(uintptr_t, (uint8_t *)&";
const uint8_t gm_sg7537j7atjen[18] = "    (void)gm_ta;\012";
const uint8_t gm_sg7hdgsa2pmf6[106] = "for (uintptr_t i = 0; i < (uintptr_t)({}); i++) if ({}(gm_sview_at({}, i * {}), {})) {{ {} = 1; break; }}";
const uint8_t gm_sg9fnspse4evr[22] = "no WebAssembly header";
const uint8_t gm_sg9jgul5mijnd[49] = "a constant's type is written as an annotation: `";
const uint8_t gm_sga4ts7goi67f[32] = ": an enum cannot include itself";
const uint8_t gm_sgankvlme129s[3] = "  ";
const uint8_t gm_sgbf02ifiteq5[31] = "this second-class value uses `";
const uint8_t gm_sgcj0gjfdljat[11] = ",\"notes\":[";
const uint8_t gm_sggmh06s4b0cs[23] = "an integer, for a base";
const uint8_t gm_sgh56n8u2lfli[138] = "(GM_LD(uintptr_t, {}.p + {}) != 0 && {}({}.code, {}.env, {}, gm_safe_val_load_ptr({}.p, {}.c, {}.c_len, 0), GM_LD(uintptr_t, {}.p + {})))";
const uint8_t gm_sgjmsnv8ccaed[49] = "typedef {} {} __attribute__((vector_size({})));\012";
const uint8_t gm_sgksioc7kn741[22] = "compiler/tir/clone.gm";
const uint8_t gm_sgmhjobbma3ob[43] = "(e)` to its tag type (\302\2476.5), not a method";
const uint8_t gm_sgp5gt1voa0tq[12] = "finish_call";
const uint8_t gm_sgvln0vb20p94[17] = "    __repl_v := ";
const uint8_t gm_sh0h8t5us2qkm[15] = "invalid escape";
const uint8_t gm_sh3p0d7e3dc4p[5] = "(p)`";
const uint8_t gm_sh4niqnmh73co[6] = "deref";
const uint8_t gm_sh4ufq9bak51r[13] = ") uint8_t b[";
const uint8_t gm_sh54qlvpeqnin[10] = "#soa {}{}";
const uint8_t gm_sh9oa60h76k1u[8] = "cancel ";
const uint8_t gm_sh9sks72142ms[17] = "` is not an enum";
const uint8_t gm_shb5mqv6etf1t[5] = "ceil";
const uint8_t gm_shb915r3l65ul[3] = "vd";
const uint8_t gm_shge5n743ua4h[3] = ":=";
const uint8_t gm_shm5oj4temhh6[33] = "    if (ta != tb) return false;\012";
const uint8_t gm_shpjv534b7s2h[159] = "cannot propagate an error of type `{}` from a function whose error type is `{}`: only an enum error type lifts (\302\24710.6); convert it with `or e => return !\342\200\246`";
const uint8_t gm_shqn2dgvujf5o[13] = "node_modules";
const uint8_t gm_shuj8drmk4t93[9] = "run_test";
const uint8_t gm_shv2qb39iqelf[31] = "`; handle the error explicitly";
const uint8_t gm_shv6kkd8qg13e[38] = "), GM_LD(uintptr_t, (const uint8_t *)";
const uint8_t gm_shvoch74oh0kq[59] = "only a `#soa` slice from `.make(n)` is freed, not an array";
const uint8_t gm_shvp36midgf58[10] = "FsOpenDir";
const uint8_t gm_si5ddoul1aupc[46] = "a field of a union has only a name and a type";
const uint8_t gm_si731m8b0sr6s[4] = "{};";
const uint8_t gm_si85rrmr85cok[12] = "lir_prepare";
const uint8_t gm_sicfped8s368m[58] = "this compile-time string points outside its data (\302\24717.4)";
const uint8_t gm_sicq1bvp13t5d[23] = "unexpected character `";
const uint8_t gm_sideqrlbldrh7[26] = "constant `@asm` templates";
const uint8_t gm_sie1pq1m4mo8b[29] = "the operands of a comparison";
const uint8_t gm_sif1vrg863mo2[93] = "attributes here must precede a `struct`, an `enum`, a `union`, an array type or a `^fn` type";
const uint8_t gm_sij7ll6bpfr98[15] = "const void *vp";
const uint8_t gm_sijvlope91krv[31] = "this assigns a place to itself";
const uint8_t gm_siklni1kauva6[6] = "(&{})";
const uint8_t gm_sil55316v69r8[23] = "to begin the enum body";
const uint8_t gm_simqpapdqf8iv[40] = "static const gm_field {}_f[] = {{{}}};\012";
const uint8_t gm_sing8pfld8brt[3] = "gm";
const uint8_t gm_sinoph5a0op58[10] = "fast_math";
const uint8_t gm_sisjr6ep7j5j0[79] = "only the first field of a struct may be `using`, and it must be a single field";
const uint8_t gm_siv0q8us9f9sh[13] = ",\"offset\":{}";
const uint8_t gm_siv1vjr1gaenb[13] = "    {} = {};";
const uint8_t gm_sj2pdhqdnnh86[3] = "* ";
const uint8_t gm_sj4o6222mnbmq[16] = "a tuple element";
const uint8_t gm_sj5itstenu9mg[12] = "gm_cap_gm_g";
const uint8_t gm_sj815koajgkmb[6] = "gm_dt";
const uint8_t gm_sj8ptihcm0srb[51] = "`{}` is not an operator; compare with `{}` (\302\2477.6)";
const uint8_t gm_sjb60mo5hejk2[6] = "round";
const uint8_t gm_sjchflvcl3bfj[9] = "remove `";
const uint8_t gm_sjds8o3l7mmnl[5] = "\"\"\"\012";
const uint8_t gm_sjg90l7q4kg8o[56] = "GM_ST(uintptr_t, (uint8_t *)&{} + {}, (uintptr_t)({}));";
const uint8_t gm_sjguhtmsnuhlj[58] = "a constant cannot hold `{}`, which contains `{}` (\302\24717.4)";
const uint8_t gm_sjk9nricijji8[45] = "`: install it from a variable with `with &x`";
const uint8_t gm_sjkg27kmogh66[7] = "<std>/";
const uint8_t gm_sjl6g0cioc503[9] = "gm_cap_l";
const uint8_t gm_sjn4krvshoajd[26] = "integer overflow in `abs`";
const uint8_t gm_sjnl36ocas0o1[11] = "constraint";
const uint8_t gm_sjns4htl73pl8[16] = "remove `return`";
const uint8_t gm_sjrfhni982v07[32] = "integer conversion out of range";
const uint8_t gm_sjrimf03ml0ct[13] = "an intrinsic";
const uint8_t gm_sk2dpusgkm375[22] = "the module directory ";
const uint8_t gm_sk3qij0lrr43j[7] = "    {}";
const uint8_t gm_sk4bpl5a3cqoi[23] = "expected a value for `";
const uint8_t gm_sk4tdtvin0g62[31] = "they take {} and {} parameters";
const uint8_t gm_sk6svdt0s2mvm[7] = ".len);";
const uint8_t gm_sk71kk4665fg9[34] = "expected comma after {}, found {}";
const uint8_t gm_sk9qhfibomcn3[48] = "`@hash(x, seed)` takes a value and a `u64` seed";
const uint8_t gm_skdalh0o0hret[59] = "a lane index of `.shuffle` must be a compile-time constant";
const uint8_t gm_skfks8nrdfdgv[5] = "\012LH:";
const uint8_t gm_skg16mqffvnq6[4] = "\342\200\246";
const uint8_t gm_skijrg68314qg[9] = "packages";
const uint8_t gm_skl3b78lo1gln[5] = "tail";
const uint8_t gm_skl3cimaihkgu[26] = "`; run it with `for x in ";
const uint8_t gm_skmr2rgcse4gr[14] = "volatile_load";
const uint8_t gm_sknjgunq9356n[30] = "static const char {}[] = {};\012";
const uint8_t gm_skqa2fjpbsodp[9] = "net_peer";
const uint8_t gm_skqb5p67mhjp2[43] = "the module directory {} has no `.gm` files";
const uint8_t gm_sktovpoobab1h[23] = "(void)gm_safe_check_r(";
const uint8_t gm_sktpp3fjerrpt[32] = "const gm_type *vd{}[] = {{{}}};";
const uint8_t gm_skucss3rkslf9[57] = "`#{}` takes no arguments and is written once: `#{} [N]T`";
const uint8_t gm_skue5huof65fj[80] = "`for` iterates over a range, an array, slice or tuple, or a call to an iterator";
const uint8_t gm_sl39pktlmgtl2[19] = "` and nothing else";
const uint8_t gm_sl7562rl6kuvh[7] = "rev={}";
const uint8_t gm_sl935l3jslu0o[28] = "invalid unicode escape `\\u{";
const uint8_t gm_sl9i9hcgkt8fd[97] = "`.bits` needs equal sizes, but `{}` has {} bytes and `{}` has {} (in an instantiation used here)";
const uint8_t gm_sl9mgk5ho4kmr[29] = "unsupported conversion to {}";
const uint8_t gm_sl9nvct67or45[3] = "if";
const uint8_t gm_sl9pujidpnv0r[4] = "o{}";
const uint8_t gm_sla1l2pt1mfvt[3] = "os";
const uint8_t gm_slbfl8l7n523s[7] = " = 1; ";
const uint8_t gm_slbn3chj3p1e1[49] = "`{}` shifts integer lanes, not the lanes of `{}`";
const uint8_t gm_slbnluika7poc[11] = "heap_remap";
const uint8_t gm_sldko3n5g3766[58] = "if ({}.ptr % {} != 0) gm_trap_misaligned({}.ptr, {}, {});";
const uint8_t gm_slfpvqm0f02j6[8] = "ldflags";
const uint8_t gm_slg1gdqpr4sdg[49] = "a constant's initializer may not perform effects";
const uint8_t gm_sljdair45oqft[31] = " are not inside any allocation";
const uint8_t gm_slku641rnhls8[7] = "gm_src";
const uint8_t gm_slltll6ecd8rl[39] = "{} {} = GM_LD({}, (uint8_t *){} + {});";
const uint8_t gm_slni8vfv3lequ[22] = "too many values for `";
const uint8_t gm_slnkfiltk5b43[57] = "internal error: not supported by the interpreter yet: {}";
const uint8_t gm_slq0l63qf1dvs[11] = "(uint64_t)";
const uint8_t gm_slu3lsfv09uua[25] = "integer and `bool` lanes";
const uint8_t gm_sm139pecc5n3p[6] = "clamp";
const uint8_t gm_sm1iup9eb4u28[13] = "this `break`";
const uint8_t gm_sm30gjvs8dlav[7] = "{}.exe";
const uint8_t gm_sm399snoi2v85[3] = "-D";
const uint8_t gm_sm7qdm4gk14td[7] = "gm_tpl";
const uint8_t gm_sm9otrmuq5hp3[34] = "this `return` leaves the function";
const uint8_t gm_smatmsv0oedot[8] = "fs_stat";
const uint8_t gm_smbmfla2idsdo[68] = "gamma cannot evaluate this `when` condition yet: it is not a `bool`";
const uint8_t gm_smjg62rnkmnon[21] = "({} {} {} \077 {} : {})";
const uint8_t gm_smlifs2umbvsq[8] = ", nb = ";
const uint8_t gm_smmd21sate669[46] = "GM_ST(uintptr_t, {}.b + {}, (uintptr_t)({}));";
const uint8_t gm_smmus0krp2svr[6] = "Sleep";
const uint8_t gm_smokc2bumuuvb[124] = "`{}` both includes the variants of `{}` and has a variant carrying it, so lifting is ambiguous; handle the error explicitly";
const uint8_t gm_smovt8m5cpa13[7] = "GM_ST(";
const uint8_t gm_smq782v21t8v5[9] = " = fill ";
const uint8_t gm_smr1r7ugehv5r[19] = "gm_buf {} = {{0}};";
const uint8_t gm_smtmd013g2edr[4] = "Shl";
const uint8_t gm_smu1qqop2463k[53] = "gm_fmin(gm_fmax((double){}, (double){}), (double){})";
const uint8_t gm_smu4n91ve4e0v[4] = "},\012";
const uint8_t gm_smu7pgtq1jgcb[54] = ", (uintptr_t)(n));\012    if (gm_safe_ptr_tagged(code)) ";
const uint8_t gm_smv20k805bk9c[15] = "{} {} {}: {}{}";
const uint8_t gm_sn47urokcort4[18] = "permission denied";
const uint8_t gm_sn57mt8igjdaa[5] = "gm_h";
const uint8_t gm_sn68oj251cu21[38] = "this use cannot be renamed on its own";
const uint8_t gm_snd69jrnj9kdn[42] = "`: it is the name of the standard library";
const uint8_t gm_snemlnnsbdb13[46] = "cannot mix `and` and `or` without parentheses";
const uint8_t gm_sni9iu6vnvsjk[44] = "`: widths are 1 to 128 with no leading zero";
const uint8_t gm_snk3kkdsb32a9[129] = "revision {} of `{}` ({}) is no longer available in the repository (a tag moved or history was rewritten\077); run `gamma update {}`";
const uint8_t gm_snlqf7m58jjdu[5] = "cast";
const uint8_t gm_snm77g00so1si[12] = ")`, `x.sat(";
const uint8_t gm_snrcl8rjg4487[8] = "trap {}";
const uint8_t gm_snt0968qgofbj[37] = "gm_fret:\012    {}\012gm_fprop:\012    {}\012}}\012";
const uint8_t gm_snvn4jaklkik3[65] = ") > (unsigned __int128)UINTPTR_MAX) \077 UINTPTR_MAX : (uintptr_t)(";
const uint8_t gm_so8cik47e3h2s[19] = ";\012static int gm_xt";
const uint8_t gm_so9iri5sgtvgk[8] = "`, so `";
const uint8_t gm_soaev64pou0k6[54] = "`{}` is not allowed in an untyped constant expression";
const uint8_t gm_sob5t135sl7q9[34] = "the package name must be a string";
const uint8_t gm_soc64bhm712u9[65] = "a deferred statement may not `break` or `continue` out of itself";
const uint8_t gm_sofbtko7t8taa[5] = "then";
const uint8_t gm_soh97sflbds87[11] = "{} (*)({})";
const uint8_t gm_soimgd0jo62fr[28] = "compiler/check/iterators.gm";
const uint8_t gm_sokpg5qd8r9va[20] = "static void *const ";
const uint8_t gm_sonhdjr4nc418[10] = "; memcpy(";
const uint8_t gm_soq0ecbboa994[21] = " holds an empty path";
const uint8_t gm_sosa5l0k6d34c[15] = ", (uint8_t *)&";
const uint8_t gm_sou1qqe3k350t[13] = "struct {} F;";
const uint8_t gm_sp02l2e4viomq[26] = "unexpected character `{}`";
const uint8_t gm_sp1784q48t8s2[4] = " };";
const uint8_t gm_sp4518j1p6r9m[19] = " *gm_Fp = (struct ";
const uint8_t gm_sp6bf9nji9g1j[9] = "severity";
const uint8_t gm_sp7619gun38fi[63] = "`{}` is visible only in the package of the module `{}` (\302\2473.3)";
const uint8_t gm_spb7dvkqr71v2[77] = "no gamma.toml found in {} or any parent directory (`gamma init` creates one)";
const uint8_t gm_spg721466o4nu[108] = "`\", file, line, col);\012    if (pn->kind == GM_NATIVE) {\012        gm_sptr sp = gm_safe_val_load_ptr(a.b, a.c, ";
const uint8_t gm_spghmfn4rjv14[22] = "timed out after {} s\012";
const uint8_t gm_sph2ok2gisvb9[28] = "    gm_sptr {}[] = {{{}}};\012";
const uint8_t gm_splof8f7gra11[8] = "=>\012{}{}";
const uint8_t gm_spr58rf5jem6i[58] = "expected an enum type or a module before `.` in a pattern";
const uint8_t gm_spuk9sqnoo3ai[13] = "'\\u{{{:x}}}'";
const uint8_t gm_sq0p2ifj52tjf[8] = "context";
const uint8_t gm_sq0vrp87uto2u[12] = "global_addr";
const uint8_t gm_sq2ta0ln2qvqo[47] = "`.{}` needs an array variable, not a temporary";
const uint8_t gm_sq5asa9kp831r[17] = "%{} = closure {}";
const uint8_t gm_sq8b2uior35pk[12] = "File exists";
const uint8_t gm_sq8e4jok48g31[48] = "internal error: a handler value without a frame";
const uint8_t gm_sq98g0itpb0cn[19] = ") has the SHA-256 ";
const uint8_t gm_sq9lne9r5j3u2[8] = " name `";
const uint8_t gm_sqbeg0292ok95[7] = "vm_gen";
const uint8_t gm_sqg9do4ma3giu[6] = "S390x";
const uint8_t gm_sqi7tb51umq69[13] = "gm_write_err";
const uint8_t gm_sqmomekcvthk1[80] = "a type or effect-set parameter is compile-time already; remove `const` (\302\24716.5)";
const uint8_t gm_sqof8dgnasnqk[69] = "array elements are written positionally; this spread has named parts";
const uint8_t gm_sqqb2v8n1lnoe[5] = "i486";
const uint8_t gm_sqr1rjjq3dpuh[17] = "` has no field `";
const uint8_t gm_sqt833mkm755s[12] = "clone_block";
const uint8_t gm_squ8omnbkkisu[9] = "Computed";
const uint8_t gm_sr12ukrgmispo[10] = "</strong>";
const uint8_t gm_sr1fqieole5kr[9] = "` is a `";
const uint8_t gm_sr1l176jjo6jp[5] = ";\012}\012";
const uint8_t gm_sr23o038u76nd[13] = "` combines `";
const uint8_t gm_sr4vl7ov3g7t6[55] = "a declaration starts here, so this `{}` was not closed";
const uint8_t gm_sr6i6ans386ga[45] = "`try` is not allowed in a deferred statement";
const uint8_t gm_sr7sfbbsona7q[10] = "ls-remote";
const uint8_t gm_srar03v1ldkqi[49] = "the root module of a program must declare `main`";
const uint8_t gm_srg30626j66d1[140] = "`{}` cannot be passed to a variadic parameter: use a C-compatible scalar of at least C `int` width or `f64`, converting explicitly (\302\24719.2)";
const uint8_t gm_srgao1ir81l50[14] = "     Skipped ";
const uint8_t gm_srkbv7g2spehb[33] = ": write `z`, not `-lz` or a path";
const uint8_t gm_srnn7fn5ngpbk[17] = "hoist_iter_value";
const uint8_t gm_srrspu7tkeoug[68] = "static const {}_t {}[1] __attribute__((aligned({}))) = {{{{{}}}}};\012";
const uint8_t gm_srua7hn34dkbr[8] = ".{}({})";
const uint8_t gm_srv7efdnr211j[12] = "globPattern";
const uint8_t gm_srvc4tdn4aqfv[7] = "--tags";
const uint8_t gm_srvl2rg1hpk9a[16] = "this performs `";
const uint8_t gm_ss27lm4pmhcij[45] = "(({})(((unsigned __int128){}u << 64) | {}u))";
const uint8_t gm_ss34ilcmun9p0[19] = ") gm_format_spec(&";
const uint8_t gm_ss6g2koqn63bf[5] = "Test";
const uint8_t gm_ss6hmjpokkg23[13] = "keyword `{}`";
const uint8_t gm_ss9d51lhe1orq[46] = "`--all` and `--older-than` cannot be combined";
const uint8_t gm_ssbb728kngg91[79] = "`{}` has a field `{}`, so a method of that name could never be called (\302\2477.10)";
const uint8_t gm_sscekt5vbls0f[18] = ") gm_trap_lanes(\"";
const uint8_t gm_sscvos19u8jd8[24] = "gm_safe_val_clear_caps(";
const uint8_t gm_sscvrrn5ee92a[97] = "gamma: the interpreter cannot run this: it reaches foreign code or assembly (use `--backend=c`)\012";
const uint8_t gm_ssdho4pv9rajn[55] = "variant `{}` has a single payload; use one sub-pattern";
const uint8_t gm_sse4og0vn1mc5[33] = "({})((__int128)({} << {}) >> {})";
const uint8_t gm_ssevkle1ss77c[13] = "`: a use at ";
const uint8_t gm_ssfhrckkphjsd[6] = "short";
const uint8_t gm_sskf3okq81n04[11] = "take_frame";
const uint8_t gm_sskmdsnq9bigv[10] = "emit_char";
const uint8_t gm_ssld67umkdenq[20] = "(uint8_t)({} == {})";
const uint8_t gm_sso4tmqr8gin2[20] = " is not aligned to ";
const uint8_t gm_ssq6je69stptv[114] = "    gm_sview d = gm_safe_mem_view(gm_safe_val_load_ptr(v.p, v.c, v.c_len, 0), gm_safe_bytes(n, {}), NULL, 0, 0);\012";
const uint8_t gm_ssqbjasrp4m5m[22] = "with completed while ";
const uint8_t gm_ssqd2isjrp8nh[11] = "ExitStatus";
const uint8_t gm_ssqmni9f9s44u[34] = "`{}(\342\200\246)` takes exactly one value";
const uint8_t gm_sssjusbjeb8fr[7] = "tag={}";
const uint8_t gm_ssud7c614kqjt[5] = "gm_v";
const uint8_t gm_ssulg3jrm3q2v[16] = " is not loaded\012";
const uint8_t gm_st52k2850n5r5[5] = " >= ";
const uint8_t gm_st6dd0k5nckh3[58] = "`#allow` takes the names of lint rules as string literals";
const uint8_t gm_st85s3r88gecq[14] = "gamma: {}: {}";
const uint8_t gm_st8i5uhn201op[37] = "\"\012version = \"0.1.0\"\012\012[dependencies]\012";
const uint8_t gm_stb42390ups9k[6] = "type ";
const uint8_t gm_stgqtu1f7bco8[8] = "<entry>";
const uint8_t gm_stkc6efbvodm1[14] = "\012version = 1\012";
const uint8_t gm_stlra8b089nel[53] = "the template of `@asm` must be a compile-time string";
const uint8_t gm_stnv0suiruu5q[11] = "did_change";
const uint8_t gm_stooh1vej0ram[16] = "unused-variable";
const uint8_t gm_stp7jrebm0auf[8] = "str {} ";
const uint8_t gm_stqsuuvp1i0pf[23] = "{} *volatile {} = &{};";
const uint8_t gm_str26682vod5l[38] = "a function has one calling convention";
const uint8_t gm_strca8t49bpqu[2] = "m";
const uint8_t gm_sts5j6f5pkov0[5] = "void";
const uint8_t gm_stv59gn45ivj9[37] = "lone leading surrogate in hex escape";
const uint8_t gm_stv6f87bn9v0e[7] = "native";
const uint8_t gm_su0h0fbu8l4ri[30] = "`{}` needs a mutable receiver";
const uint8_t gm_su28d8kir9fan[10] = "pat-bind ";
const uint8_t gm_su43dt5mihp55[22] = "((struct {} *){})->{}";
const uint8_t gm_su58q188fvc2a[12] = "atomic_swap";
const uint8_t gm_su5aphvk91ma7[44] = "after the element of the condition sequence";
const uint8_t gm_su5dv07glhc06[37] = "an import binding cannot have a type";
const uint8_t gm_su5tga7voctrl[7] = "gamma ";
const uint8_t gm_sueo2nge7h013[14] = "ULL << 64) | ";
const uint8_t gm_sujli4dml3ipq[8] = "message";
const uint8_t gm_suu5j5c20v4ok[15] = "flag_offset = ";
const uint8_t gm_suvfev0p3no04[9] = "global{}";
const uint8_t gm_suvioac7tr94t[10] = "__PPC64__";
const uint8_t gm_sv0285a7k6k1l[13] = "with_operand";
const uint8_t gm_sv44jtv8t2k3l[81] = "    uintptr_t na = GM_LD(uintptr_t, a.p + {}), nb = GM_LD(uintptr_t, b.p + {});\012";
const uint8_t gm_sv4jvo5eoeo8t[7] = "--bare";
const uint8_t gm_sv780b5h8ctvg[28] = "gm_sptr ev{}; size_t evn{};";
const uint8_t gm_svdsal9bavsj8[21] = "`}}` to close the {}";
const uint8_t gm_svgiumrfk8vkf[73] = "the template has {}, but a `{}` is given (in an instantiation used here)";
const uint8_t gm_svhs0h289qk4r[27] = "    {} gm_gr;\012    {}({});\012";
const uint8_t gm_svivu54u4uhtg[8] = "jsonrpc";
const uint8_t gm_svj2mudio0eed[18] = "</code></dt>\012<dd>";
const uint8_t gm_svjffj72141sf[6] = "(...)";
const uint8_t gm_svjl1hr0jvvbv[9] = "GM_CONV(";
const uint8_t gm_svpdinmqvv7hk[12] = "the local `";
const uint8_t gm_svq539fg740gg[7] = ", &evn";
const uint8_t gm_svsbh0404ivr6[6] = "add `";
const uint8_t gm_svtktff6b3snn[3] = "so";
const uint8_t gm_svurqcoqldl32[83] = "a rest parameter must be the last parameter (other than `@caller_location()` ones)";
void *const gm_hd3t1u951rul[] = {(void *)gm_dt3t1u951rul_0, (void *)gm_dt3t1u951rul_1};
void *const gm_hl0rnfda8el8_sso7d0d[] = {(void *)gm_f_for_body_vk8f3f9_sso7d0d};
void *const gm_hl1dff3qu660[] = {(void *)gm_f_for_body_qbokh49};
void *const gm_hl5l4hothoad[] = {(void *)gm_f_for_body_545055n};
void *const gm_hl7rod30noq3_sso7d0d[] = {(void *)gm_f_for_body_uffukrf_sso7d0d};
void *const gm_hl9njjuoe6v6_sso7d0d[] = {(void *)gm_f_for_body_6ngvuvq_sso7d0d};
void *const gm_hlesi65u7h1t[] = {(void *)gm_f_for_body_2n758ft};
void *const gm_hli6tjrorh02[] = {(void *)gm_f_for_body_sbqhuk0};
void *const gm_hlinnrcqopuj_sso7d0d[] = {(void *)gm_f_for_body_kocuepv_sso7d0d};
void *const gm_hlm9jcccmpr5[] = {(void *)gm_f_for_body_1198uu1};
void *const gm_hltts3assvi4_sso7d0d[] = {(void *)gm_f_for_body_ivv15ad_sso7d0d};
