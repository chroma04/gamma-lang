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
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; } gm_c66tv9kq8na_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c7983l5vkhl_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c8nggig81m0_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_10_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_2_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_9_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cl2be5u9pqk_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_clkdg6jbli4_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cp0utnbgndu_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[8]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[8]; const void *f52; uint8_t f53[8]; const void *f54; uint8_t f55[8]; const void *f56; uint8_t f57[8]; const void *f58; uint8_t f59[8]; const void *f60; uint8_t f61[8]; const void *f62; uint8_t f63[8]; const void *f64; uint8_t f65[8]; const void *f66; uint8_t f67[8]; const void *f68; uint8_t f69[8]; const void *f70; uint8_t f71[8]; const void *f72; uint8_t f73[8]; const void *f74; uint8_t f75[8]; const void *f76; uint8_t f77[8]; const void *f78; uint8_t f79[8]; const void *f80; uint8_t f81[8]; const void *f82; uint8_t f83[8]; const void *f84; uint8_t f85[8]; const void *f86; uint8_t f87[8]; const void *f88; uint8_t f89[8]; const void *f90; uint8_t f91[8]; const void *f92; uint8_t f93[8]; const void *f94; uint8_t f95[8]; const void *f96; uint8_t f97[8]; const void *f98; uint8_t f99[8]; const void *f100; uint8_t f101[8]; const void *f102; uint8_t f103[8]; const void *f104; uint8_t f105[8]; const void *f106; uint8_t f107[8]; const void *f108; uint8_t f109[8]; const void *f110; uint8_t f111[8]; const void *f112; uint8_t f113[8]; const void *f114; uint8_t f115[8]; const void *f116; uint8_t f117[8]; const void *f118; uint8_t f119[8]; const void *f120; uint8_t f121[8]; const void *f122; uint8_t f123[8]; const void *f124; uint8_t f125[8]; const void *f126; uint8_t f127[8]; const void *f128; uint8_t f129[8]; const void *f130; uint8_t f131[8]; const void *f132; uint8_t f133[8]; const void *f134; uint8_t f135[8]; const void *f136; uint8_t f137[8]; const void *f138; uint8_t f139[8]; const void *f140; uint8_t f141[8]; const void *f142; uint8_t f143[8]; const void *f144; uint8_t f145[8]; const void *f146; uint8_t f147[8]; const void *f148; uint8_t f149[8]; const void *f150; uint8_t f151[8]; const void *f152; uint8_t f153[8]; const void *f154; uint8_t f155[8]; const void *f156; uint8_t f157[8]; const void *f158; uint8_t f159[8]; const void *f160; uint8_t f161[8]; const void *f162; uint8_t f163[8]; const void *f164; uint8_t f165[8]; const void *f166; uint8_t f167[8]; const void *f168; uint8_t f169[8]; const void *f170; uint8_t f171[8]; const void *f172; uint8_t f173[8]; const void *f174; uint8_t f175[8]; const void *f176; uint8_t f177[8]; const void *f178; uint8_t f179[8]; const void *f180; uint8_t f181[8]; const void *f182; uint8_t f183[8]; const void *f184; uint8_t f185[8]; const void *f186; uint8_t f187[8]; const void *f188; uint8_t f189[8]; const void *f190; uint8_t f191[8]; const void *f192; uint8_t f193[8]; const void *f194; uint8_t f195[8]; const void *f196; uint8_t f197[8]; const void *f198; uint8_t f199[8]; const void *f200; uint8_t f201[8]; const void *f202; uint8_t f203[8]; const void *f204; uint8_t f205[8]; const void *f206; uint8_t f207[8]; const void *f208; uint8_t f209[8]; const void *f210; uint8_t f211[8]; const void *f212; uint8_t f213[8]; const void *f214; uint8_t f215[8]; const void *f216; uint8_t f217[8]; const void *f218; uint8_t f219[8]; const void *f220; uint8_t f221[8]; const void *f222; uint8_t f223[8]; const void *f224; uint8_t f225[8]; const void *f226; uint8_t f227[8]; const void *f228; uint8_t f229[8]; const void *f230; uint8_t f231[8]; const void *f232; uint8_t f233[8]; const void *f234; uint8_t f235[8]; const void *f236; uint8_t f237[8]; const void *f238; uint8_t f239[8]; const void *f240; uint8_t f241[8]; const void *f242; uint8_t f243[8]; const void *f244; uint8_t f245[8]; const void *f246; uint8_t f247[8]; const void *f248; uint8_t f249[8]; const void *f250; uint8_t f251[8]; const void *f252; uint8_t f253[8]; const void *f254; uint8_t f255[8]; const void *f256; uint8_t f257[8]; const void *f258; uint8_t f259[8]; const void *f260; uint8_t f261[8]; const void *f262; uint8_t f263[8]; const void *f264; uint8_t f265[8]; const void *f266; uint8_t f267[8]; const void *f268; uint8_t f269[8]; const void *f270; uint8_t f271[8]; const void *f272; uint8_t f273[8]; const void *f274; uint8_t f275[8]; const void *f276; uint8_t f277[8]; const void *f278; uint8_t f279[8]; const void *f280; uint8_t f281[8]; const void *f282; uint8_t f283[8]; const void *f284; uint8_t f285[8]; const void *f286; uint8_t f287[8]; const void *f288; uint8_t f289[8]; const void *f290; uint8_t f291[8]; const void *f292; uint8_t f293[8]; const void *f294; uint8_t f295[8]; const void *f296; uint8_t f297[8]; const void *f298; uint8_t f299[8]; const void *f300; uint8_t f301[8]; const void *f302; uint8_t f303[8]; const void *f304; uint8_t f305[8]; const void *f306; uint8_t f307[8]; const void *f308; uint8_t f309[8]; const void *f310; uint8_t f311[8]; const void *f312; uint8_t f313[8]; const void *f314; uint8_t f315[8]; const void *f316; uint8_t f317[8]; const void *f318; uint8_t f319[8]; const void *f320; uint8_t f321[8]; const void *f322; uint8_t f323[8]; const void *f324; uint8_t f325[8]; const void *f326; uint8_t f327[8]; const void *f328; uint8_t f329[8]; const void *f330; uint8_t f331[8]; const void *f332; uint8_t f333[8]; const void *f334; uint8_t f335[8]; const void *f336; uint8_t f337[8]; const void *f338; uint8_t f339[8]; const void *f340; uint8_t f341[8]; const void *f342; uint8_t f343[8]; const void *f344; uint8_t f345[8]; const void *f346; uint8_t f347[8]; const void *f348; uint8_t f349[8]; const void *f350; uint8_t f351[8]; const void *f352; uint8_t f353[8]; const void *f354; uint8_t f355[8]; const void *f356; uint8_t f357[8]; const void *f358; uint8_t f359[8]; const void *f360; uint8_t f361[8]; const void *f362; uint8_t f363[8]; const void *f364; uint8_t f365[8]; const void *f366; uint8_t f367[8]; const void *f368; uint8_t f369[8]; const void *f370; uint8_t f371[8]; const void *f372; uint8_t f373[8]; const void *f374; uint8_t f375[8]; const void *f376; uint8_t f377[8]; const void *f378; uint8_t f379[8]; const void *f380; uint8_t f381[8]; const void *f382; uint8_t f383[8]; const void *f384; uint8_t f385[8]; const void *f386; uint8_t f387[8]; const void *f388; uint8_t f389[8]; const void *f390; uint8_t f391[8]; const void *f392; uint8_t f393[8]; const void *f394; uint8_t f395[8]; const void *f396; uint8_t f397[8]; const void *f398; uint8_t f399[8]; const void *f400; uint8_t f401[8]; const void *f402; uint8_t f403[8]; const void *f404; uint8_t f405[8]; const void *f406; uint8_t f407[8]; const void *f408; uint8_t f409[8]; const void *f410; uint8_t f411[8]; const void *f412; uint8_t f413[8]; const void *f414; uint8_t f415[8]; const void *f416; uint8_t f417[8]; const void *f418; uint8_t f419[8]; const void *f420; uint8_t f421[8]; const void *f422; uint8_t f423[8]; const void *f424; uint8_t f425[8]; const void *f426; uint8_t f427[8]; const void *f428; uint8_t f429[8]; const void *f430; uint8_t f431[8]; const void *f432; uint8_t f433[8]; const void *f434; uint8_t f435[8]; const void *f436; uint8_t f437[8]; const void *f438; uint8_t f439[8]; const void *f440; uint8_t f441[8]; const void *f442; uint8_t f443[8]; const void *f444; uint8_t f445[8]; const void *f446; uint8_t f447[8]; const void *f448; uint8_t f449[8]; const void *f450; uint8_t f451[8]; const void *f452; uint8_t f453[8]; const void *f454; uint8_t f455[8]; const void *f456; uint8_t f457[8]; const void *f458; uint8_t f459[8]; const void *f460; uint8_t f461[8]; const void *f462; uint8_t f463[8]; const void *f464; uint8_t f465[8]; const void *f466; uint8_t f467[8]; const void *f468; uint8_t f469[8]; const void *f470; uint8_t f471[8]; const void *f472; uint8_t f473[8]; const void *f474; uint8_t f475[8]; const void *f476; uint8_t f477[8]; const void *f478; uint8_t f479[8]; const void *f480; uint8_t f481[8]; const void *f482; uint8_t f483[8]; const void *f484; uint8_t f485[8]; const void *f486; uint8_t f487[8]; const void *f488; uint8_t f489[8]; const void *f490; uint8_t f491[8]; const void *f492; uint8_t f493[8]; const void *f494; uint8_t f495[8]; const void *f496; uint8_t f497[8]; const void *f498; uint8_t f499[8]; const void *f500; uint8_t f501[8]; const void *f502; uint8_t f503[8]; const void *f504; uint8_t f505[8]; const void *f506; uint8_t f507[8]; const void *f508; uint8_t f509[8]; const void *f510; uint8_t f511[8]; const void *f512; uint8_t f513[8]; const void *f514; uint8_t f515[8]; const void *f516; uint8_t f517[8]; const void *f518; uint8_t f519[8]; const void *f520; uint8_t f521[8]; const void *f522; uint8_t f523[8]; const void *f524; uint8_t f525[8]; const void *f526; uint8_t f527[8]; const void *f528; uint8_t f529[8]; const void *f530; uint8_t f531[8]; const void *f532; uint8_t f533[8]; const void *f534; uint8_t f535[8]; const void *f536; uint8_t f537[8]; const void *f538; uint8_t f539[8]; const void *f540; uint8_t f541[8]; const void *f542; uint8_t f543[8]; const void *f544; uint8_t f545[8]; const void *f546; uint8_t f547[8]; const void *f548; uint8_t f549[8]; const void *f550; uint8_t f551[8]; const void *f552; uint8_t f553[8]; const void *f554; uint8_t f555[8]; const void *f556; uint8_t f557[8]; const void *f558; uint8_t f559[8]; const void *f560; uint8_t f561[8]; const void *f562; uint8_t f563[8]; const void *f564; uint8_t f565[8]; const void *f566; uint8_t f567[8]; const void *f568; uint8_t f569[8]; const void *f570; uint8_t f571[8]; const void *f572; uint8_t f573[8]; const void *f574; uint8_t f575[8]; const void *f576; uint8_t f577[8]; const void *f578; uint8_t f579[8]; const void *f580; uint8_t f581[8]; const void *f582; uint8_t f583[8]; const void *f584; uint8_t f585[8]; const void *f586; uint8_t f587[8]; const void *f588; uint8_t f589[8]; const void *f590; uint8_t f591[8]; const void *f592; uint8_t f593[8]; const void *f594; uint8_t f595[8]; const void *f596; uint8_t f597[8]; const void *f598; uint8_t f599[8]; const void *f600; uint8_t f601[8]; const void *f602; uint8_t f603[8]; const void *f604; uint8_t f605[8]; const void *f606; uint8_t f607[8]; const void *f608; uint8_t f609[8]; const void *f610; uint8_t f611[8]; const void *f612; uint8_t f613[8]; const void *f614; uint8_t f615[8]; const void *f616; uint8_t f617[8]; const void *f618; uint8_t f619[8]; const void *f620; uint8_t f621[8]; const void *f622; uint8_t f623[8]; const void *f624; uint8_t f625[8]; const void *f626; uint8_t f627[8]; const void *f628; uint8_t f629[8]; const void *f630; uint8_t f631[8]; const void *f632; uint8_t f633[8]; const void *f634; uint8_t f635[8]; const void *f636; uint8_t f637[8]; const void *f638; uint8_t f639[8]; const void *f640; uint8_t f641[8]; const void *f642; uint8_t f643[8]; const void *f644; uint8_t f645[8]; const void *f646; uint8_t f647[8]; const void *f648; uint8_t f649[8]; const void *f650; uint8_t f651[8]; const void *f652; uint8_t f653[8]; const void *f654; uint8_t f655[8]; const void *f656; uint8_t f657[8]; const void *f658; uint8_t f659[8]; const void *f660; uint8_t f661[8]; const void *f662; uint8_t f663[8]; const void *f664; uint8_t f665[8]; const void *f666; uint8_t f667[8]; const void *f668; uint8_t f669[8]; const void *f670; uint8_t f671[8]; const void *f672; uint8_t f673[8]; const void *f674; uint8_t f675[8]; const void *f676; uint8_t f677[8]; const void *f678; uint8_t f679[8]; const void *f680; uint8_t f681[8]; const void *f682; uint8_t f683[8]; const void *f684; uint8_t f685[8]; const void *f686; uint8_t f687[8]; const void *f688; uint8_t f689[8]; const void *f690; uint8_t f691[8]; const void *f692; uint8_t f693[8]; const void *f694; uint8_t f695[8]; const void *f696; uint8_t f697[8]; const void *f698; uint8_t f699[8]; const void *f700; uint8_t f701[8]; const void *f702; uint8_t f703[8]; const void *f704; uint8_t f705[8]; const void *f706; uint8_t f707[8]; const void *f708; uint8_t f709[8]; const void *f710; uint8_t f711[8]; const void *f712; uint8_t f713[8]; const void *f714; uint8_t f715[8]; const void *f716; uint8_t f717[8]; const void *f718; uint8_t f719[8]; const void *f720; uint8_t f721[8]; const void *f722; uint8_t f723[8]; const void *f724; uint8_t f725[8]; const void *f726; uint8_t f727[8]; const void *f728; uint8_t f729[8]; const void *f730; uint8_t f731[8]; const void *f732; uint8_t f733[8]; const void *f734; uint8_t f735[8]; const void *f736; uint8_t f737[8]; const void *f738; uint8_t f739[8]; const void *f740; uint8_t f741[8]; const void *f742; uint8_t f743[8]; const void *f744; uint8_t f745[8]; const void *f746; uint8_t f747[8]; const void *f748; uint8_t f749[8]; const void *f750; uint8_t f751[8]; const void *f752; uint8_t f753[8]; const void *f754; uint8_t f755[8]; const void *f756; uint8_t f757[8]; const void *f758; uint8_t f759[8]; const void *f760; uint8_t f761[8]; const void *f762; uint8_t f763[8]; const void *f764; uint8_t f765[8]; const void *f766; uint8_t f767[8]; const void *f768; uint8_t f769[8]; const void *f770; uint8_t f771[8]; const void *f772; uint8_t f773[8]; const void *f774; uint8_t f775[8]; const void *f776; uint8_t f777[8]; const void *f778; uint8_t f779[8]; const void *f780; uint8_t f781[8]; const void *f782; uint8_t f783[8]; const void *f784; uint8_t f785[8]; const void *f786; uint8_t f787[8]; const void *f788; uint8_t f789[8]; const void *f790; uint8_t f791[8]; const void *f792; uint8_t f793[8]; const void *f794; uint8_t f795[8]; const void *f796; uint8_t f797[8]; const void *f798; uint8_t f799[8]; const void *f800; uint8_t f801[8]; const void *f802; uint8_t f803[8]; const void *f804; uint8_t f805[8]; const void *f806; uint8_t f807[8]; const void *f808; uint8_t f809[8]; const void *f810; uint8_t f811[8]; const void *f812; uint8_t f813[8]; const void *f814; uint8_t f815[8]; const void *f816; uint8_t f817[8]; const void *f818; uint8_t f819[8]; const void *f820; uint8_t f821[8]; const void *f822; uint8_t f823[8]; const void *f824; uint8_t f825[8]; const void *f826; uint8_t f827[8]; const void *f828; uint8_t f829[8]; const void *f830; uint8_t f831[8]; const void *f832; uint8_t f833[8]; const void *f834; uint8_t f835[8]; const void *f836; uint8_t f837[8]; const void *f838; uint8_t f839[8]; const void *f840; uint8_t f841[8]; const void *f842; uint8_t f843[8]; const void *f844; uint8_t f845[8]; const void *f846; uint8_t f847[8]; const void *f848; uint8_t f849[8]; const void *f850; uint8_t f851[8]; const void *f852; uint8_t f853[8]; const void *f854; uint8_t f855[8]; const void *f856; uint8_t f857[8]; const void *f858; uint8_t f859[8]; const void *f860; uint8_t f861[8]; const void *f862; uint8_t f863[8]; const void *f864; uint8_t f865[8]; const void *f866; uint8_t f867[8]; const void *f868; uint8_t f869[8]; const void *f870; uint8_t f871[8]; const void *f872; uint8_t f873[8]; const void *f874; uint8_t f875[8]; const void *f876; uint8_t f877[8]; const void *f878; uint8_t f879[8]; const void *f880; uint8_t f881[8]; const void *f882; uint8_t f883[8]; const void *f884; uint8_t f885[8]; const void *f886; uint8_t f887[8]; const void *f888; uint8_t f889[8]; const void *f890; uint8_t f891[8]; const void *f892; uint8_t f893[8]; const void *f894; uint8_t f895[8]; const void *f896; uint8_t f897[8]; const void *f898; uint8_t f899[8]; const void *f900; uint8_t f901[8]; const void *f902; uint8_t f903[8]; const void *f904; uint8_t f905[8]; const void *f906; uint8_t f907[8]; const void *f908; uint8_t f909[8]; const void *f910; uint8_t f911[8]; const void *f912; uint8_t f913[8]; const void *f914; uint8_t f915[8]; const void *f916; uint8_t f917[8]; const void *f918; uint8_t f919[8]; const void *f920; uint8_t f921[8]; const void *f922; uint8_t f923[8]; const void *f924; uint8_t f925[8]; const void *f926; uint8_t f927[8]; const void *f928; uint8_t f929[8]; const void *f930; uint8_t f931[8]; const void *f932; uint8_t f933[8]; const void *f934; uint8_t f935[8]; const void *f936; uint8_t f937[8]; const void *f938; uint8_t f939[8]; const void *f940; uint8_t f941[8]; const void *f942; uint8_t f943[8]; const void *f944; uint8_t f945[8]; const void *f946; uint8_t f947[8]; const void *f948; uint8_t f949[8]; const void *f950; uint8_t f951[8]; const void *f952; uint8_t f953[8]; const void *f954; uint8_t f955[8]; const void *f956; uint8_t f957[8]; const void *f958; uint8_t f959[8]; const void *f960; uint8_t f961[8]; const void *f962; uint8_t f963[8]; const void *f964; uint8_t f965[8]; const void *f966; uint8_t f967[8]; const void *f968; uint8_t f969[8]; const void *f970; uint8_t f971[8]; const void *f972; uint8_t f973[8]; const void *f974; uint8_t f975[8]; const void *f976; uint8_t f977[8]; const void *f978; uint8_t f979[8]; const void *f980; uint8_t f981[8]; const void *f982; uint8_t f983[8]; const void *f984; uint8_t f985[8]; const void *f986; uint8_t f987[8]; const void *f988; uint8_t f989[8]; const void *f990; uint8_t f991[8]; const void *f992; uint8_t f993[8]; const void *f994; uint8_t f995[8]; const void *f996; uint8_t f997[8]; const void *f998; uint8_t f999[8]; const void *f1000; uint8_t f1001[8]; const void *f1002; uint8_t f1003[8]; const void *f1004; uint8_t f1005[8]; const void *f1006; uint8_t f1007[8]; const void *f1008; uint8_t f1009[8]; const void *f1010; uint8_t f1011[8]; const void *f1012; uint8_t f1013[8]; const void *f1014; uint8_t f1015[8]; const void *f1016; uint8_t f1017[8]; const void *f1018; uint8_t f1019[8]; const void *f1020; uint8_t f1021[8]; const void *f1022; uint8_t f1023[8]; const void *f1024; uint8_t f1025[8]; const void *f1026; uint8_t f1027[8]; const void *f1028; uint8_t f1029[8]; const void *f1030; uint8_t f1031[8]; const void *f1032; uint8_t f1033[8]; const void *f1034; uint8_t f1035[8]; const void *f1036; uint8_t f1037[8]; const void *f1038; uint8_t f1039[8]; const void *f1040; uint8_t f1041[8]; const void *f1042; uint8_t f1043[8]; const void *f1044; uint8_t f1045[8]; const void *f1046; uint8_t f1047[8]; const void *f1048; uint8_t f1049[8]; const void *f1050; uint8_t f1051[8]; const void *f1052; uint8_t f1053[8]; const void *f1054; uint8_t f1055[8]; const void *f1056; uint8_t f1057[8]; const void *f1058; uint8_t f1059[8]; const void *f1060; uint8_t f1061[8]; const void *f1062; uint8_t f1063[8]; const void *f1064; uint8_t f1065[8]; const void *f1066; uint8_t f1067[8]; const void *f1068; uint8_t f1069[8]; const void *f1070; uint8_t f1071[8]; const void *f1072; uint8_t f1073[8]; const void *f1074; uint8_t f1075[8]; const void *f1076; uint8_t f1077[8]; const void *f1078; uint8_t f1079[8]; const void *f1080; uint8_t f1081[8]; const void *f1082; uint8_t f1083[8]; const void *f1084; uint8_t f1085[8]; const void *f1086; uint8_t f1087[8]; const void *f1088; uint8_t f1089[8]; const void *f1090; uint8_t f1091[8]; const void *f1092; uint8_t f1093[8]; const void *f1094; uint8_t f1095[8]; const void *f1096; uint8_t f1097[8]; const void *f1098; uint8_t f1099[8]; const void *f1100; uint8_t f1101[8]; const void *f1102; uint8_t f1103[8]; const void *f1104; uint8_t f1105[8]; const void *f1106; uint8_t f1107[8]; const void *f1108; uint8_t f1109[8]; const void *f1110; uint8_t f1111[8]; const void *f1112; uint8_t f1113[8]; const void *f1114; uint8_t f1115[8]; const void *f1116; uint8_t f1117[8]; const void *f1118; uint8_t f1119[8]; const void *f1120; uint8_t f1121[8]; const void *f1122; uint8_t f1123[8]; const void *f1124; uint8_t f1125[8]; const void *f1126; uint8_t f1127[8]; const void *f1128; uint8_t f1129[8]; const void *f1130; uint8_t f1131[8]; const void *f1132; uint8_t f1133[8]; const void *f1134; uint8_t f1135[8]; const void *f1136; uint8_t f1137[8]; const void *f1138; uint8_t f1139[8]; const void *f1140; uint8_t f1141[8]; const void *f1142; uint8_t f1143[8]; const void *f1144; uint8_t f1145[8]; const void *f1146; uint8_t f1147[8]; const void *f1148; uint8_t f1149[8]; const void *f1150; uint8_t f1151[8]; const void *f1152; uint8_t f1153[8]; const void *f1154; uint8_t f1155[8]; const void *f1156; uint8_t f1157[8]; const void *f1158; uint8_t f1159[8]; const void *f1160; uint8_t f1161[8]; const void *f1162; uint8_t f1163[8]; const void *f1164; uint8_t f1165[8]; const void *f1166; uint8_t f1167[8]; const void *f1168; uint8_t f1169[8]; const void *f1170; uint8_t f1171[8]; const void *f1172; uint8_t f1173[8]; const void *f1174; uint8_t f1175[8]; const void *f1176; uint8_t f1177[8]; const void *f1178; uint8_t f1179[8]; const void *f1180; uint8_t f1181[8]; const void *f1182; uint8_t f1183[8]; const void *f1184; uint8_t f1185[8]; const void *f1186; uint8_t f1187[8]; const void *f1188; uint8_t f1189[8]; const void *f1190; uint8_t f1191[8]; const void *f1192; uint8_t f1193[8]; const void *f1194; uint8_t f1195[8]; const void *f1196; uint8_t f1197[8]; } gm_cp6e9le2s3b_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[8]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[8]; const void *f52; uint8_t f53[8]; const void *f54; uint8_t f55[8]; const void *f56; uint8_t f57[8]; const void *f58; uint8_t f59[8]; const void *f60; uint8_t f61[8]; const void *f62; uint8_t f63[8]; const void *f64; uint8_t f65[8]; const void *f66; uint8_t f67[8]; const void *f68; uint8_t f69[8]; const void *f70; uint8_t f71[8]; const void *f72; uint8_t f73[8]; const void *f74; uint8_t f75[8]; const void *f76; uint8_t f77[8]; const void *f78; uint8_t f79[8]; const void *f80; uint8_t f81[8]; const void *f82; uint8_t f83[8]; const void *f84; uint8_t f85[8]; } gm_cphj36bitbq_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_ctdm11uuaj6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k11oab1ggqf_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3fi6v0k8sr_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3id17vjpra_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k5e1r4pi5oj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k65opt6g4vq_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k75ddu6h5hv_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k93ip4f9vku_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kb2go92uedh_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kbjuehk73tp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kegkt72eebj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kfm1qbbcsmt_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kftmvu8ec95_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_khk00gk8s5j_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kihe7gkku11_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjqpf95jhcm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjqtme9m883_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kk5ukl25cch_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kkficfa4906_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klgvvagp4ub_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kmjl5rl264s_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kmnip3ksasl_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_knd9t7rk4d2_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kq9hk6r9m7a_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ks02qmb23ct_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kuq117q63ko_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kurhtg5s6of_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kvki9q68d6f_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
struct gm_fr_check_link_glakqpq {
    gm_frame h;
    uint64_t l3; /* depth */
    gm_tl572d7579hns ret;
    gm_b0_1 w0;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_for_body_1avb45k {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_jhm4cip {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_li1e9pi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_ukps8ob {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* parts */
    gm_b0_1 ret;
    gm_b0_1 w0;
};
struct gm_fr_leaves_directory_kq5llq4 {
    gm_frame h;
    uint8_t ret;
    gm_b0_1 w0;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_06va7u3(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_1avb45k(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_4t65pq2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_i0nupsh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_jhm4cip(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_li1e9pi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_mmilfv4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_q76qj5u_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
extern const uint8_t gm_c03kvtq8f52[13] __attribute__((aligned(1)));
extern const uint8_t gm_c04t6omvfot[8] __attribute__((aligned(1)));
extern const uint8_t gm_c05dq01rane[23] __attribute__((aligned(1)));
extern const uint8_t gm_c0660dl2qrg[13] __attribute__((aligned(1)));
extern const uint8_t gm_c088f1pjmfm[17] __attribute__((aligned(1)));
extern const uint8_t gm_c0bh2hq2q1t[18] __attribute__((aligned(1)));
extern const uint8_t gm_c0btph8uhrf[16] __attribute__((aligned(1)));
extern const uint8_t gm_c0caevmrgj7[15] __attribute__((aligned(1)));
extern const uint8_t gm_c0csrvqf684[12] __attribute__((aligned(1)));
extern const uint8_t gm_c0dnc7rtvkn[10] __attribute__((aligned(1)));
extern const uint8_t gm_c0fud42m96a[14] __attribute__((aligned(1)));
extern const uint8_t gm_c0htbj7rpau[13] __attribute__((aligned(1)));
extern const uint8_t gm_c0i06lnpscs[14] __attribute__((aligned(1)));
extern const uint8_t gm_c0ls87ilbuf[11] __attribute__((aligned(1)));
extern const uint8_t gm_c0nmflsjn73[33] __attribute__((aligned(1)));
extern const uint8_t gm_c0nre4icjau[1] __attribute__((aligned(1)));
extern const uint8_t gm_c0ocv2md26k[9] __attribute__((aligned(1)));
extern const uint8_t gm_c0pc16otld5[16] __attribute__((aligned(1)));
extern const uint8_t gm_c0q53fhssj2[16] __attribute__((aligned(1)));
extern const uint8_t gm_c0rg58erk6j[16] __attribute__((aligned(1)));
extern const uint8_t gm_c0spps9dvt3[9] __attribute__((aligned(1)));
extern const uint8_t gm_c0v1mamm3tr[10] __attribute__((aligned(1)));
extern const uint8_t gm_c100tmpvofg[12] __attribute__((aligned(1)));
extern const uint8_t gm_c11cruo6mud[18] __attribute__((aligned(1)));
extern const uint8_t gm_c11so8ltoji[14] __attribute__((aligned(1)));
extern const uint8_t gm_c15uorog55b[10] __attribute__((aligned(1)));
extern const uint8_t gm_c17dijich2j[83] __attribute__((aligned(1)));
extern const uint8_t gm_c197846e6os[14] __attribute__((aligned(1)));
extern const uint8_t gm_c19scujv4gq[6] __attribute__((aligned(1)));
extern const uint8_t gm_c1acbdql0t8[8] __attribute__((aligned(1)));
extern const uint8_t gm_c1asbstbtf2[6] __attribute__((aligned(1)));
extern const uint8_t gm_c1cb3lujqna[1222] __attribute__((aligned(1)));
extern const uint8_t gm_c1e56h5qre5[7] __attribute__((aligned(1)));
extern const uint8_t gm_c1ee2jgvme4[13] __attribute__((aligned(1)));
extern const uint8_t gm_c1fcgpf1rtt[16] __attribute__((aligned(1)));
extern const uint8_t gm_c1gqp1l9f93[17] __attribute__((aligned(1)));
extern const uint8_t gm_c1ij4q8blj5[11] __attribute__((aligned(1)));
extern const uint8_t gm_c1imibc5054[15] __attribute__((aligned(1)));
extern const uint8_t gm_c1kkbl7a93h[22] __attribute__((aligned(1)));
extern const uint8_t gm_c1m49utf476[4] __attribute__((aligned(1)));
extern const uint8_t gm_c1mmp904pgt[15] __attribute__((aligned(1)));
extern const uint8_t gm_c1rlc5orstl[12] __attribute__((aligned(1)));
extern const uint8_t gm_c1rsu383oii[9] __attribute__((aligned(1)));
extern const uint8_t gm_c1slqts3bs5[15] __attribute__((aligned(1)));
extern const uint8_t gm_c20odh0sdt2[15] __attribute__((aligned(1)));
extern const uint8_t gm_c2269q62thh[12] __attribute__((aligned(1)));
extern const uint8_t gm_c23e1m08asv[18] __attribute__((aligned(1)));
extern const uint8_t gm_c241cctja8s[11] __attribute__((aligned(1)));
extern const uint8_t gm_c24q61g93qt[11] __attribute__((aligned(1)));
extern const uint8_t gm_c25t684jqmn[9] __attribute__((aligned(1)));
extern const uint8_t gm_c26k2cmdar0[14] __attribute__((aligned(1)));
extern const uint8_t gm_c27b405dr89[13] __attribute__((aligned(1)));
extern const uint8_t gm_c27bjdl5csp[8] __attribute__((aligned(1)));
extern const uint8_t gm_c2aflp0e4uq[12] __attribute__((aligned(1)));
extern const uint8_t gm_c2c24nq4bio[15] __attribute__((aligned(1)));
extern const uint8_t gm_c2djfjtl5jc[11] __attribute__((aligned(1)));
extern const uint8_t gm_c2f7k3os038[14] __attribute__((aligned(1)));
extern const uint8_t gm_c2ffvsm9gs4[11] __attribute__((aligned(1)));
extern const uint8_t gm_c2freibtk3b[8] __attribute__((aligned(1)));
extern const uint8_t gm_c2frtd0b8r5[7] __attribute__((aligned(1)));
extern const uint8_t gm_c2im5cngga6[7] __attribute__((aligned(1)));
extern const uint8_t gm_c2ipgotikt6[11] __attribute__((aligned(1)));
extern const uint8_t gm_c2lb3kk6lqo[16] __attribute__((aligned(1)));
extern const uint8_t gm_c2m9n9gcpg3[15] __attribute__((aligned(1)));
extern const uint8_t gm_c2op939ds8p[12] __attribute__((aligned(1)));
extern const uint8_t gm_c2p7lrlvdi0[15] __attribute__((aligned(1)));
extern const uint8_t gm_c2qpjifv1ld[14] __attribute__((aligned(1)));
extern const uint8_t gm_c2r9gra7lio[7] __attribute__((aligned(1)));
extern const uint8_t gm_c2t4kbif91b[12] __attribute__((aligned(1)));
extern const uint8_t gm_c31unevet2f[21] __attribute__((aligned(1)));
extern const uint8_t gm_c34540c6a0n[17] __attribute__((aligned(1)));
extern const uint8_t gm_c37ep5ut79f[18] __attribute__((aligned(1)));
extern const uint8_t gm_c37hraegscf[13] __attribute__((aligned(1)));
extern const uint8_t gm_c38ik6g56l1[11] __attribute__((aligned(1)));
extern const uint8_t gm_c3av1quak3f[11] __attribute__((aligned(1)));
extern const uint8_t gm_c3bao16nud9[9] __attribute__((aligned(1)));
extern const uint8_t gm_c3f9r0dc30f[10] __attribute__((aligned(1)));
extern const uint8_t gm_c3id6r2coqv[20] __attribute__((aligned(1)));
extern const uint8_t gm_c3kocbd3l5h[4] __attribute__((aligned(1)));
extern const uint8_t gm_c3lnnelfs1b[21] __attribute__((aligned(1)));
extern const uint8_t gm_c3mcmu6d619[12] __attribute__((aligned(1)));
extern const uint8_t gm_c3nd43chafr[10] __attribute__((aligned(1)));
extern const uint8_t gm_c3ns59c89a9[14] __attribute__((aligned(1)));
extern const uint8_t gm_c3qn6vjgett[16] __attribute__((aligned(1)));
extern const uint8_t gm_c3qovimlhhe[15] __attribute__((aligned(1)));
extern const uint8_t gm_c3s0tb02lm3[18] __attribute__((aligned(1)));
extern const uint8_t gm_c42hi35gano[10] __attribute__((aligned(1)));
extern const uint8_t gm_c433keo1ggm[5] __attribute__((aligned(1)));
extern const uint8_t gm_c43le3enhbn[4] __attribute__((aligned(1)));
extern const uint8_t gm_c480929q330[19] __attribute__((aligned(1)));
extern const uint8_t gm_c48gr1ojkqv[17] __attribute__((aligned(1)));
extern const uint8_t gm_c48j8grr4q9[15] __attribute__((aligned(1)));
extern const uint8_t gm_c492nfh1fs8[10] __attribute__((aligned(1)));
extern const uint8_t gm_c4acu09247h[6] __attribute__((aligned(1)));
extern const uint8_t gm_c4ano5rc7vg[7] __attribute__((aligned(1)));
extern const uint8_t gm_c4b4noc2csc[8] __attribute__((aligned(1)));
extern const uint8_t gm_c4bm59qba84[23] __attribute__((aligned(1)));
extern const uint8_t gm_c4d8od8j2iq[18] __attribute__((aligned(1)));
extern const uint8_t gm_c4defuocam2[1] __attribute__((aligned(8)));
extern const uint8_t gm_c4e0dkfb786[13] __attribute__((aligned(1)));
extern const uint8_t gm_c4e7a6l6ps8[8] __attribute__((aligned(1)));
extern const uint8_t gm_c4ed3cksrg6[11] __attribute__((aligned(1)));
extern const uint8_t gm_c4eteliahlv[14] __attribute__((aligned(1)));
extern const uint8_t gm_c4f2cgckmo6[7] __attribute__((aligned(1)));
extern const uint8_t gm_c4foiq72jnv[13] __attribute__((aligned(1)));
extern const uint8_t gm_c4h781n4rpp[19] __attribute__((aligned(1)));
extern const uint8_t gm_c4jo1ru98ne[16] __attribute__((aligned(1)));
extern const uint8_t gm_c4jpk3oa4uu[13] __attribute__((aligned(1)));
extern const uint8_t gm_c4l5s5incp0[19] __attribute__((aligned(1)));
extern const uint8_t gm_c4lko3t5ju6[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4qolmv12v6[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4s196taj87[13] __attribute__((aligned(1)));
extern const uint8_t gm_c4sfno1abeu[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4tiuh7mk2d[11] __attribute__((aligned(1)));
extern const uint8_t gm_c4vhchl556o[8] __attribute__((aligned(1)));
extern const uint8_t gm_c50adde393h[14] __attribute__((aligned(1)));
extern const uint8_t gm_c51h2a975nm[15] __attribute__((aligned(1)));
extern const uint8_t gm_c51kem98eiq[6] __attribute__((aligned(1)));
extern const uint8_t gm_c53qrtqpd07[8] __attribute__((aligned(1)));
extern const uint8_t gm_c594frs1v47[15] __attribute__((aligned(1)));
extern const uint8_t gm_c59blfh29ob[18] __attribute__((aligned(1)));
extern const uint8_t gm_c5a23j3tfa3[12] __attribute__((aligned(1)));
extern const uint8_t gm_c5b41g3fbf5[14] __attribute__((aligned(1)));
extern const uint8_t gm_c5d1il4hm71[11] __attribute__((aligned(1)));
extern const uint8_t gm_c5f8b5uebou[14] __attribute__((aligned(1)));
extern const uint8_t gm_c5gng4s095i[13] __attribute__((aligned(1)));
extern const uint8_t gm_c5hre2j9ibr[14] __attribute__((aligned(1)));
extern const uint8_t gm_c5kknk2pfl1[10] __attribute__((aligned(1)));
extern const uint8_t gm_c5luqso7mfs[14] __attribute__((aligned(1)));
extern const uint8_t gm_c5n7fqq657d[12] __attribute__((aligned(1)));
extern const uint8_t gm_c5ss5fgs318[15] __attribute__((aligned(1)));
extern const uint8_t gm_c61qv5675vc[2] __attribute__((aligned(1)));
extern const uint8_t gm_c63ghkp9ih6[15] __attribute__((aligned(1)));
extern const uint8_t gm_c64sa63uljg[1] __attribute__((aligned(1)));
extern const uint8_t gm_c653lc0efgo[3] __attribute__((aligned(1)));
extern const uint8_t gm_c65kr1rsgn9[7] __attribute__((aligned(1)));
extern const gm_c66tv9kq8na_t gm_c66tv9kq8na[1] __attribute__((aligned(8)));
extern const uint8_t gm_c67l2omvcu8[7] __attribute__((aligned(1)));
extern const uint8_t gm_c68ho62j6bo[13] __attribute__((aligned(1)));
extern const uint8_t gm_c68mc5mhvi1[19] __attribute__((aligned(1)));
extern const uint8_t gm_c68uhc73qvb[12] __attribute__((aligned(1)));
extern const uint8_t gm_c695ht3i3k5[14] __attribute__((aligned(1)));
extern const uint8_t gm_c699d0m66pa[1] __attribute__((aligned(1)));
extern const uint8_t gm_c6a30ikp8fo[15] __attribute__((aligned(1)));
extern const uint8_t gm_c6bqo8ii8vq[7] __attribute__((aligned(1)));
extern const uint8_t gm_c6ds7o5p0dl[12] __attribute__((aligned(1)));
extern const uint8_t gm_c6e1e5f7q12[15] __attribute__((aligned(1)));
extern const uint8_t gm_c6fqpnlmjmc[1] __attribute__((aligned(8)));
extern const uint8_t gm_c6jvl3vmif9[12] __attribute__((aligned(1)));
extern const uint8_t gm_c6nkahpi8fl[13] __attribute__((aligned(1)));
extern const uint8_t gm_c6r225ceh3n[12] __attribute__((aligned(1)));
extern const uint8_t gm_c6r7ohrn28c[10] __attribute__((aligned(1)));
extern const uint8_t gm_c6sqv7a1g02[11] __attribute__((aligned(1)));
extern const uint8_t gm_c6t2sauq8nd[11] __attribute__((aligned(1)));
extern const uint8_t gm_c6t56m8l89c[12] __attribute__((aligned(1)));
extern const uint8_t gm_c6tree4ndtq[7] __attribute__((aligned(1)));
extern const uint8_t gm_c6u3v68ndhj[15] __attribute__((aligned(1)));
extern const uint8_t gm_c6uns2odhuj[13] __attribute__((aligned(1)));
extern const uint8_t gm_c70eumvf0f6[15] __attribute__((aligned(1)));
extern const uint8_t gm_c70jcg669ii[44] __attribute__((aligned(1)));
extern const uint8_t gm_c72qoat2dt1[14] __attribute__((aligned(1)));
extern const uint8_t gm_c77kjqc655v[13] __attribute__((aligned(1)));
extern const gm_c7983l5vkhl_t gm_c7983l5vkhl[1] __attribute__((aligned(8)));
extern const uint8_t gm_c79qbqmpu02[32] __attribute__((aligned(1)));
extern const uint8_t gm_c7eacg5v6am[16] __attribute__((aligned(1)));
extern const uint8_t gm_c7eioqmqiu6[15] __attribute__((aligned(1)));
extern const uint8_t gm_c7fv6lh2vg3[13] __attribute__((aligned(1)));
extern const uint8_t gm_c7h6rk2na3p[11] __attribute__((aligned(1)));
extern const uint8_t gm_c7hqd62uf06[12] __attribute__((aligned(1)));
extern const uint8_t gm_c7ivttjsl5n[11] __attribute__((aligned(1)));
extern const uint8_t gm_c7k2o7e3uv7[3] __attribute__((aligned(1)));
extern const uint8_t gm_c7n1f8euoe1[9] __attribute__((aligned(1)));
extern const uint8_t gm_c7q4pcbii9j[9] __attribute__((aligned(1)));
extern const uint8_t gm_c7q4r4q2tnb[13] __attribute__((aligned(1)));
extern const uint8_t gm_c8072e25pav[10] __attribute__((aligned(1)));
extern const uint8_t gm_c82i6abqvvu[4] __attribute__((aligned(1)));
extern const uint8_t gm_c88n5pv1fet[10] __attribute__((aligned(1)));
extern const uint8_t gm_c89a5bj2oq9[14] __attribute__((aligned(1)));
extern const uint8_t gm_c8a5oj09f3a[19] __attribute__((aligned(1)));
extern const uint8_t gm_c8bfg2d11o2[22] __attribute__((aligned(1)));
extern const uint8_t gm_c8gaf7j8138[22] __attribute__((aligned(1)));
extern const uint8_t gm_c8hio7kt7f2[19] __attribute__((aligned(1)));
extern const uint8_t gm_c8jm3cic2p2[8] __attribute__((aligned(1)));
extern const uint8_t gm_c8jnk1j66q0[18] __attribute__((aligned(1)));
extern const uint8_t gm_c8nfq84m99e[8] __attribute__((aligned(1)));
extern const gm_c8nggig81m0_t gm_c8nggig81m0[1] __attribute__((aligned(8)));
extern const uint8_t gm_c8qk6i2aotp[17] __attribute__((aligned(1)));
extern const uint8_t gm_c8r2duigecd[14] __attribute__((aligned(1)));
extern const uint8_t gm_c8s084ng4de[16] __attribute__((aligned(1)));
extern const uint8_t gm_c8tjo77lsae[14] __attribute__((aligned(1)));
extern const uint8_t gm_c90i44v9v1f[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9238tf84vk[22] __attribute__((aligned(1)));
extern const uint8_t gm_c95prt5qpss[12] __attribute__((aligned(1)));
extern const uint8_t gm_c97f5362n6p[8] __attribute__((aligned(1)));
extern const uint8_t gm_c98mgr654o2[10] __attribute__((aligned(1)));
extern const uint8_t gm_c9954nr2v1a[15] __attribute__((aligned(1)));
extern const uint8_t gm_c9a271do7fs[11] __attribute__((aligned(1)));
extern const uint8_t gm_c9b2t6lu6lt[15] __attribute__((aligned(1)));
extern const uint8_t gm_c9bq2l695cq[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9fm3i11c4h[15] __attribute__((aligned(1)));
extern const uint8_t gm_c9fqc2bf42n[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9ghfk0trtf[16] __attribute__((aligned(1)));
extern const uint8_t gm_c9gkcakrq1i[11] __attribute__((aligned(1)));
extern const uint8_t gm_c9glveennm9[7] __attribute__((aligned(1)));
extern const uint8_t gm_c9iiia32dp5[18] __attribute__((aligned(1)));
extern const uint8_t gm_c9ir9e81b22[16] __attribute__((aligned(1)));
extern const uint8_t gm_c9jnpk2uevr[10] __attribute__((aligned(1)));
extern const uint8_t gm_c9johhk66ek[10] __attribute__((aligned(1)));
extern const uint8_t gm_c9lbkjk02t8[17] __attribute__((aligned(1)));
extern const uint8_t gm_c9n447mn3q9[5] __attribute__((aligned(1)));
extern const uint8_t gm_c9p0tmanf44[23] __attribute__((aligned(1)));
extern const uint8_t gm_c9pcm9jqphk[14] __attribute__((aligned(1)));
extern const uint8_t gm_c9qosghcc88[15] __attribute__((aligned(1)));
extern const uint8_t gm_c9smt58mcql[5] __attribute__((aligned(1)));
extern const uint8_t gm_c9t4n7mh0lq[14] __attribute__((aligned(1)));
extern const uint8_t gm_c9vs9vsb4ar[6] __attribute__((aligned(1)));
extern const uint8_t gm_ca0akrifg58[14] __attribute__((aligned(1)));
extern const uint8_t gm_ca51k21t9rf[12] __attribute__((aligned(1)));
extern const uint8_t gm_ca55ovqslsj[18] __attribute__((aligned(1)));
extern const uint8_t gm_ca7mh5hv8l5[16] __attribute__((aligned(1)));
extern const uint8_t gm_cabtod6rc2s[13] __attribute__((aligned(1)));
extern const uint8_t gm_cagfleu9fci[10] __attribute__((aligned(1)));
extern const uint8_t gm_caifttnthfr[12] __attribute__((aligned(1)));
extern const uint8_t gm_cajq7m8gl2m[17] __attribute__((aligned(1)));
extern const uint8_t gm_cak5arv7glo[12] __attribute__((aligned(1)));
extern const uint8_t gm_cak7ipm5057[14] __attribute__((aligned(1)));
extern const uint8_t gm_cann553t369[12] __attribute__((aligned(1)));
extern const uint8_t gm_caq0k4c91mi[18] __attribute__((aligned(1)));
extern const uint8_t gm_caqh9thokkk[24] __attribute__((aligned(1)));
extern const uint8_t gm_carv2m0e6dh[15] __attribute__((aligned(1)));
extern const uint8_t gm_cas4sbdf6ub[12] __attribute__((aligned(1)));
extern const uint8_t gm_casa74lusba[13] __attribute__((aligned(1)));
extern const uint8_t gm_cavffrutlg5[9] __attribute__((aligned(1)));
extern const uint8_t gm_cb0ipsu9omv[3] __attribute__((aligned(1)));
extern const uint8_t gm_cb0luo4jte5[18] __attribute__((aligned(1)));
extern const uint8_t gm_cb17gan042q[14] __attribute__((aligned(1)));
extern const uint8_t gm_cb1b2stq2t5[14] __attribute__((aligned(1)));
extern const uint8_t gm_cb1bjqupj4a[16] __attribute__((aligned(1)));
extern const uint8_t gm_cb42o9tqcp2[102] __attribute__((aligned(1)));
extern const uint8_t gm_cb5c36ghdu6[12] __attribute__((aligned(1)));
extern const uint8_t gm_cb5fv0thuuc[10] __attribute__((aligned(1)));
extern const uint8_t gm_cb6b4o0ehfr[7] __attribute__((aligned(1)));
extern const uint8_t gm_cb6odgs71gd[20] __attribute__((aligned(1)));
extern const uint8_t gm_cb84gtrvgt0[11] __attribute__((aligned(1)));
extern const uint8_t gm_cb8hqfgtfat[14] __attribute__((aligned(1)));
extern const uint8_t gm_cba40t6v371[13] __attribute__((aligned(1)));
extern const uint8_t gm_cbablqr5s1c[13] __attribute__((aligned(1)));
extern const uint8_t gm_cbcvgdu9hqq[13] __attribute__((aligned(1)));
extern const uint8_t gm_cbd75ecd4s7[14] __attribute__((aligned(1)));
extern const uint8_t gm_cbf2ih7acs5[20] __attribute__((aligned(1)));
extern const uint8_t gm_cbg49j387l1[6] __attribute__((aligned(1)));
extern const uint8_t gm_cbi1ka67seh[10] __attribute__((aligned(1)));
extern const uint8_t gm_cbi5mkirf80[13] __attribute__((aligned(1)));
extern const uint8_t gm_cbi5pp6m0f5[21] __attribute__((aligned(1)));
extern const uint8_t gm_cbnieqf5gp6[15] __attribute__((aligned(1)));
extern const uint8_t gm_cbptat62j4q[20] __attribute__((aligned(1)));
extern const uint8_t gm_cbq5t0gc1dc[17] __attribute__((aligned(1)));
extern const uint8_t gm_cbrv3dl2a81[15] __attribute__((aligned(1)));
extern const uint8_t gm_cbt7lbehtvt[6] __attribute__((aligned(1)));
extern const uint8_t gm_cbu1tl2371s[13] __attribute__((aligned(1)));
extern const uint8_t gm_cbv1jva9loc[13] __attribute__((aligned(1)));
extern const uint8_t gm_cc0nqs7g9n0[20] __attribute__((aligned(1)));
extern const uint8_t gm_cc1tlbeodau[18] __attribute__((aligned(1)));
extern const uint8_t gm_cc265s94i15[13] __attribute__((aligned(1)));
extern const uint8_t gm_cc3h8j5qa96[21] __attribute__((aligned(1)));
extern const uint8_t gm_cc528pfc0ba[12] __attribute__((aligned(1)));
extern const uint8_t gm_cc5iio3s0t7[8] __attribute__((aligned(1)));
extern const uint8_t gm_cc69mnah8ql[20] __attribute__((aligned(1)));
extern const uint8_t gm_cc771kqodrp[11] __attribute__((aligned(1)));
extern const uint8_t gm_ccaqojd6mu3[11] __attribute__((aligned(1)));
extern const uint8_t gm_ccb8g03q3co[13] __attribute__((aligned(1)));
extern const uint8_t gm_ccc6k799hit[15] __attribute__((aligned(1)));
extern const uint8_t gm_ccddt1g7sm4[7] __attribute__((aligned(1)));
extern const uint8_t gm_ccdoi2lmgjf[16] __attribute__((aligned(1)));
extern const uint8_t gm_ccdrkf6s38f[12] __attribute__((aligned(1)));
extern const uint8_t gm_cce3ngkp902[17] __attribute__((aligned(1)));
extern const uint8_t gm_ccfd3o5fgtk[10] __attribute__((aligned(1)));
extern const uint8_t gm_ccga4ogj2t8[20] __attribute__((aligned(1)));
extern const uint8_t gm_ccjrv67icbu[9] __attribute__((aligned(1)));
extern const uint8_t gm_ccliptj8gld[6] __attribute__((aligned(1)));
extern const uint8_t gm_ccln5rkhiat[4] __attribute__((aligned(1)));
extern const uint8_t gm_ccmh5m35p12[12] __attribute__((aligned(1)));
extern const uint8_t gm_ccq673m4u5l[5] __attribute__((aligned(1)));
extern const uint8_t gm_ccvq6ak5vqt[21] __attribute__((aligned(1)));
extern const uint8_t gm_ccvscor2u0k[18] __attribute__((aligned(1)));
extern const uint8_t gm_cd08h1gi9e5[7] __attribute__((aligned(1)));
extern const uint8_t gm_cd3dapj0eq6[18] __attribute__((aligned(1)));
extern const uint8_t gm_cd3fq2rn5pa[16] __attribute__((aligned(1)));
extern const uint8_t gm_cd3q9n6fv6s[19] __attribute__((aligned(1)));
extern const uint8_t gm_cd51936obu3[12] __attribute__((aligned(1)));
extern const uint8_t gm_cd7i6q5c116[16] __attribute__((aligned(1)));
extern const uint8_t gm_cd7v519ep5g[29] __attribute__((aligned(1)));
extern const uint8_t gm_cd9e038sdui[12] __attribute__((aligned(1)));
extern const uint8_t gm_cdbp9fkom39[14] __attribute__((aligned(1)));
extern const uint8_t gm_cdcnhdo9vq1[21] __attribute__((aligned(1)));
extern const uint8_t gm_cdeh13viquh[4] __attribute__((aligned(1)));
extern const uint8_t gm_cdgsmpuieso[9] __attribute__((aligned(1)));
extern const uint8_t gm_cdhp3orov5g[5] __attribute__((aligned(1)));
extern const uint8_t gm_cdl3fbltda1[8] __attribute__((aligned(1)));
extern const uint8_t gm_cdl9cejs0rn[12] __attribute__((aligned(1)));
extern const uint8_t gm_cdlukmnnhk2[5] __attribute__((aligned(1)));
extern const uint8_t gm_cdm82qt9q4k[12] __attribute__((aligned(1)));
extern const uint8_t gm_cdmg1tph9ts[4] __attribute__((aligned(1)));
extern const uint8_t gm_cdom2bacick[16] __attribute__((aligned(1)));
extern const uint8_t gm_cdpgsefppds[10] __attribute__((aligned(1)));
extern const uint8_t gm_cdpvll58o05[13] __attribute__((aligned(1)));
extern const uint8_t gm_cdrae7psjg7[11] __attribute__((aligned(1)));
extern const uint8_t gm_cdthdal4qv0[15] __attribute__((aligned(1)));
extern const uint8_t gm_cduitbi3610[12] __attribute__((aligned(1)));
extern const uint8_t gm_ce2q07fhme9[17] __attribute__((aligned(1)));
extern const uint8_t gm_ce77olu46sf[13] __attribute__((aligned(1)));
extern const uint8_t gm_ce8njs30j3v[12] __attribute__((aligned(1)));
extern const uint8_t gm_ce9f2pjjje5[12] __attribute__((aligned(1)));
extern const uint8_t gm_ce9kahcvfp7[1] __attribute__((aligned(8)));
extern const uint8_t gm_cefchqjjr9i[10] __attribute__((aligned(1)));
extern const uint8_t gm_cefcq4de5hm[15] __attribute__((aligned(1)));
extern const uint8_t gm_ceg13fmd9p5[9] __attribute__((aligned(1)));
extern const uint8_t gm_ceguol74t45[14] __attribute__((aligned(1)));
extern const uint8_t gm_cekcekjs3gd[10] __attribute__((aligned(1)));
extern const uint8_t gm_cekmcinv8vj[7] __attribute__((aligned(1)));
extern const uint8_t gm_cekoi5eji44[17] __attribute__((aligned(1)));
extern const uint8_t gm_cel26emnef3[20] __attribute__((aligned(1)));
extern const uint8_t gm_cel6p901dc1[1] __attribute__((aligned(1)));
extern const uint8_t gm_cenbs8unhg6[4] __attribute__((aligned(1)));
extern const uint8_t gm_cesm14gq4bu[7] __attribute__((aligned(1)));
extern const uint8_t gm_ceu6l3kq8nd[8] __attribute__((aligned(1)));
extern const uint8_t gm_ceuvetpfmu1[9] __attribute__((aligned(1)));
extern const uint8_t gm_cev5rda6e2v[9] __attribute__((aligned(1)));
extern const uint8_t gm_cf0ui6v3nnl[19] __attribute__((aligned(1)));
extern const uint8_t gm_cf2tvhrkb4i[10] __attribute__((aligned(1)));
extern const uint8_t gm_cf3lu5esp0u[14] __attribute__((aligned(1)));
extern const uint8_t gm_cf4vtl8gkem[12] __attribute__((aligned(1)));
extern const uint8_t gm_cf54sk0hptm[14] __attribute__((aligned(1)));
extern const uint8_t gm_cf5963erfuv[11] __attribute__((aligned(1)));
extern const uint8_t gm_cf5loitcbc7[13] __attribute__((aligned(1)));
extern const uint8_t gm_cf61b9g709r[1] __attribute__((aligned(1)));
extern const uint8_t gm_cf7gjp3gbgb[10] __attribute__((aligned(1)));
extern const uint8_t gm_cfb9giqa8mh[15] __attribute__((aligned(1)));
extern const uint8_t gm_cfi8d9kslon[16] __attribute__((aligned(1)));
extern const uint8_t gm_cfk8q0p4akd[15] __attribute__((aligned(1)));
extern const uint8_t gm_cflqo61nhfn[11] __attribute__((aligned(1)));
extern const uint8_t gm_cfr7n5gii13[15] __attribute__((aligned(1)));
extern const uint8_t gm_cftil4g103c[5] __attribute__((aligned(1)));
extern const uint8_t gm_cfuh3bd2uhp[15] __attribute__((aligned(1)));
extern const uint8_t gm_cg0jqpbrhpd[7] __attribute__((aligned(1)));
extern const uint8_t gm_cg0qc0a3nbc[13] __attribute__((aligned(1)));
extern const uint8_t gm_cg59ak5330k[6] __attribute__((aligned(1)));
extern const uint8_t gm_cg5ec9mh47d[14] __attribute__((aligned(1)));
extern const uint8_t gm_cg6fnvcs65l[14] __attribute__((aligned(1)));
extern const uint8_t gm_cg6k9801bth[17] __attribute__((aligned(1)));
extern const uint8_t gm_cg842tbmph7[18] __attribute__((aligned(1)));
extern const uint8_t gm_cg8anee4p8m[12] __attribute__((aligned(1)));
extern const uint8_t gm_cg98lutcd3q[4] __attribute__((aligned(1)));
extern const uint8_t gm_cga7o6vv6ee[15] __attribute__((aligned(1)));
extern const uint8_t gm_cgcjrbm1g6g[15] __attribute__((aligned(1)));
extern const uint8_t gm_cgf671q5abp[24] __attribute__((aligned(1)));
extern const uint8_t gm_cgfs9o831rl[14] __attribute__((aligned(1)));
extern const uint8_t gm_cggj86v0jcf[12] __attribute__((aligned(1)));
extern const uint8_t gm_cgh4vmvnuqq[19] __attribute__((aligned(1)));
extern const uint8_t gm_cgiigsh8vkh[14] __attribute__((aligned(1)));
extern const uint8_t gm_cgkdfvdhonu[9] __attribute__((aligned(1)));
extern const uint8_t gm_cgmg6s6oruj[9] __attribute__((aligned(1)));
extern const uint8_t gm_cgnordttsce[18] __attribute__((aligned(1)));
extern const uint8_t gm_cgol2nacsqk[16] __attribute__((aligned(1)));
extern const uint8_t gm_cgos6lji9bu[13] __attribute__((aligned(1)));
extern const uint8_t gm_cgq7ggnu657[4] __attribute__((aligned(1)));
extern const gm_cgsmfcq937e_10_t gm_cgsmfcq937e_10[1] __attribute__((aligned(8)));
extern const gm_cgsmfcq937e_2_t gm_cgsmfcq937e_2[1] __attribute__((aligned(8)));
extern const gm_cgsmfcq937e_9_t gm_cgsmfcq937e_9[1] __attribute__((aligned(8)));
extern const uint8_t gm_cgtbnn5bp9d[20] __attribute__((aligned(1)));
extern const uint8_t gm_cgu8ejs3v7e[15] __attribute__((aligned(1)));
extern const uint8_t gm_cgvgpan28ho[14] __attribute__((aligned(1)));
extern const uint8_t gm_ch037afqg9e[8] __attribute__((aligned(1)));
extern const uint8_t gm_ch22e08kfdr[13] __attribute__((aligned(1)));
extern const uint8_t gm_ch58soc9162[17] __attribute__((aligned(1)));
extern const uint8_t gm_ch7oo2qq0ut[9] __attribute__((aligned(1)));
extern const uint8_t gm_chaj72g8c5s[17] __attribute__((aligned(1)));
extern const uint8_t gm_chbia2vdp3k[15] __attribute__((aligned(1)));
extern const uint8_t gm_chbnvalqv2a[10] __attribute__((aligned(1)));
extern const uint8_t gm_chc64a7ppp0[18] __attribute__((aligned(1)));
extern const uint8_t gm_chfkhuko9hq[14] __attribute__((aligned(1)));
extern const uint8_t gm_chi829lc7qj[1] __attribute__((aligned(16)));
extern const uint8_t gm_chmgsf0ktbq[22] __attribute__((aligned(1)));
extern const uint8_t gm_chood7kcjcb[12] __attribute__((aligned(1)));
extern const uint8_t gm_chqnsheihng[10] __attribute__((aligned(1)));
extern const uint8_t gm_chrlrh6k1o9[13] __attribute__((aligned(1)));
extern const uint8_t gm_chsnc6dou61[8] __attribute__((aligned(1)));
extern const uint8_t gm_chtudgm173t[18] __attribute__((aligned(1)));
extern const uint8_t gm_ci00ppa1bel[12] __attribute__((aligned(1)));
extern const uint8_t gm_ci17v7eu7ie[19] __attribute__((aligned(1)));
extern const uint8_t gm_ci1tl4jubja[3] __attribute__((aligned(1)));
extern const uint8_t gm_ci223akpfkn[16] __attribute__((aligned(1)));
extern const uint8_t gm_ci2bhfu4ubs[11] __attribute__((aligned(1)));
extern const uint8_t gm_ci2iqof1473[7] __attribute__((aligned(1)));
extern const uint8_t gm_ci4ad5vg608[18] __attribute__((aligned(1)));
extern const uint8_t gm_ci5i3g6ghat[6] __attribute__((aligned(1)));
extern const uint8_t gm_ci68fq7nrih[12] __attribute__((aligned(1)));
extern const uint8_t gm_ci7ltc3ee4j[18] __attribute__((aligned(1)));
extern const uint8_t gm_ci7nr7ssi4g[5] __attribute__((aligned(1)));
extern const uint8_t gm_ci7ttfv93n2[7] __attribute__((aligned(1)));
extern const uint8_t gm_ci99o9vi17o[13] __attribute__((aligned(1)));
extern const uint8_t gm_cic48qb07ll[13] __attribute__((aligned(1)));
extern const uint8_t gm_cici33oq4ej[20] __attribute__((aligned(1)));
extern const uint8_t gm_cidchnt428c[16] __attribute__((aligned(1)));
extern const uint8_t gm_cift5pqfpf8[5] __attribute__((aligned(1)));
extern const uint8_t gm_ciia4m9tqv8[10] __attribute__((aligned(1)));
extern const uint8_t gm_cin6h1l3go3[13] __attribute__((aligned(1)));
extern const uint8_t gm_cioj23mg93b[12] __attribute__((aligned(1)));
extern const uint8_t gm_cip5k6jgpv8[14] __attribute__((aligned(1)));
extern const uint8_t gm_ciq7897ja75[9] __attribute__((aligned(1)));
extern const uint8_t gm_ciqrn504k8k[4] __attribute__((aligned(1)));
extern const uint8_t gm_cirsidicnv5[13] __attribute__((aligned(1)));
extern const uint8_t gm_cisccfblppd[12] __attribute__((aligned(1)));
extern const uint8_t gm_cj0lnpin8vf[8] __attribute__((aligned(1)));
extern const uint8_t gm_cj1udbejkfl[11] __attribute__((aligned(1)));
extern const uint8_t gm_cj76dagv726[20] __attribute__((aligned(1)));
extern const uint8_t gm_cj7laggo1tk[6] __attribute__((aligned(1)));
extern const uint8_t gm_cj7nahkq5l2[12] __attribute__((aligned(1)));
extern const uint8_t gm_cj995feuhv1[7] __attribute__((aligned(1)));
extern const uint8_t gm_cj9r9fkdnql[10] __attribute__((aligned(1)));
extern const uint8_t gm_cjbn9224cfj[13] __attribute__((aligned(1)));
extern const uint8_t gm_cjcqap7qqvt[8] __attribute__((aligned(1)));
extern const uint8_t gm_cjdp9s2b8ke[8] __attribute__((aligned(1)));
extern const uint8_t gm_cjefihoe3rr[17] __attribute__((aligned(1)));
extern const uint8_t gm_cjgbo7pf7l2[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjh1pb84eq6[10] __attribute__((aligned(1)));
extern const uint8_t gm_cjh95t4uk5k[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjkjej9frod[19] __attribute__((aligned(1)));
extern const uint8_t gm_cjle7e3h4j4[9] __attribute__((aligned(1)));
extern const uint8_t gm_cjn30rfvho1[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjnllnc298p[14] __attribute__((aligned(1)));
extern const uint8_t gm_cjpdn70aq3a[11] __attribute__((aligned(1)));
extern const uint8_t gm_cjq99pesus8[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjstjqqs297[13] __attribute__((aligned(1)));
extern const uint8_t gm_cjul3bcvdmj[11] __attribute__((aligned(1)));
extern const uint8_t gm_ck4g4c2hdsa[10] __attribute__((aligned(1)));
extern const uint8_t gm_ck59a4ecfbc[5] __attribute__((aligned(1)));
extern const uint8_t gm_ck5m2h3unvq[6] __attribute__((aligned(1)));
extern const uint8_t gm_ck88viuse17[11] __attribute__((aligned(1)));
extern const uint8_t gm_ck8bo9svqss[19] __attribute__((aligned(1)));
extern const uint8_t gm_ck8l81gmvfi[16] __attribute__((aligned(1)));
extern const uint8_t gm_ck9verl6deo[15] __attribute__((aligned(1)));
extern const uint8_t gm_ckb6o81culo[15] __attribute__((aligned(1)));
extern const uint8_t gm_ckc03ktjg1c[7] __attribute__((aligned(1)));
extern const uint8_t gm_ckflgpabal2[17] __attribute__((aligned(1)));
extern const uint8_t gm_ckhre4rk0rs[11] __attribute__((aligned(1)));
extern const uint8_t gm_cki3q9005l7[15] __attribute__((aligned(1)));
extern const uint8_t gm_ckit8mba9h3[13] __attribute__((aligned(1)));
extern const uint8_t gm_ckjrvb0mn8f[17] __attribute__((aligned(1)));
extern const uint8_t gm_ckktjln24es[6] __attribute__((aligned(1)));
extern const uint8_t gm_cklb4dbvuld[15] __attribute__((aligned(1)));
extern const uint8_t gm_ckmag0qa3u4[24] __attribute__((aligned(1)));
extern const uint8_t gm_cko648ve9m7[16] __attribute__((aligned(1)));
extern const uint8_t gm_ckq1gt8akee[12] __attribute__((aligned(1)));
extern const uint8_t gm_cksjfqi5g5s[6] __attribute__((aligned(1)));
extern const uint8_t gm_cksroj8n6f5[14] __attribute__((aligned(1)));
extern const uint8_t gm_cktlopdqk3m[9] __attribute__((aligned(1)));
extern const uint8_t gm_cktmp0nqk24[15] __attribute__((aligned(1)));
extern const uint8_t gm_ckuc9iov2bu[15] __attribute__((aligned(1)));
extern const uint8_t gm_cl0hppgo82u[15] __attribute__((aligned(1)));
extern const uint8_t gm_cl1tr3o4lht[17] __attribute__((aligned(1)));
extern const uint8_t gm_cl2418bpicq[18] __attribute__((aligned(1)));
extern const gm_cl2be5u9pqk_t gm_cl2be5u9pqk[1] __attribute__((aligned(8)));
extern const uint8_t gm_cl4vq2cmg3n[16] __attribute__((aligned(1)));
extern const uint8_t gm_claji31rv9b[20] __attribute__((aligned(1)));
extern const uint8_t gm_clcchfce70r[32] __attribute__((aligned(1)));
extern const uint8_t gm_clcnshqt4f1[20] __attribute__((aligned(1)));
extern const uint8_t gm_cldj6nf33o6[23] __attribute__((aligned(1)));
extern const uint8_t gm_clemmbrgdba[11] __attribute__((aligned(1)));
extern const uint8_t gm_clg75lk6drj[12] __attribute__((aligned(1)));
extern const uint8_t gm_clhfr55otb3[18] __attribute__((aligned(1)));
extern const uint8_t gm_clhun18l9s1[12] __attribute__((aligned(1)));
extern const uint8_t gm_clifm8v213v[11] __attribute__((aligned(1)));
extern const uint8_t gm_clj0gt4t09v[22] __attribute__((aligned(1)));
extern const gm_clkdg6jbli4_t gm_clkdg6jbli4[1] __attribute__((aligned(8)));
extern const uint8_t gm_cllaloc6sik[12] __attribute__((aligned(1)));
extern const uint8_t gm_clm5mvufmk9[13] __attribute__((aligned(1)));
extern const uint8_t gm_clma2v59acp[10] __attribute__((aligned(1)));
extern const uint8_t gm_clrg49sa5in[13] __attribute__((aligned(1)));
extern const uint8_t gm_cltqof9gbo3[14] __attribute__((aligned(1)));
extern const uint8_t gm_cluh5v2kndo[13] __attribute__((aligned(1)));
extern const uint8_t gm_clukgoosode[7] __attribute__((aligned(1)));
extern const uint8_t gm_cluuni5so2r[12] __attribute__((aligned(1)));
extern const uint8_t gm_clvdqps7o3b[12] __attribute__((aligned(1)));
extern const uint8_t gm_clvno23ud9b[10] __attribute__((aligned(1)));
extern const uint8_t gm_cm0erh7ivkm[9] __attribute__((aligned(1)));
extern const uint8_t gm_cm0lj8jocl0[15] __attribute__((aligned(1)));
extern const uint8_t gm_cm2vo5683ud[14] __attribute__((aligned(1)));
extern const uint8_t gm_cm3oujaa22u[13] __attribute__((aligned(1)));
extern const uint8_t gm_cm46qg9drac[14] __attribute__((aligned(1)));
extern const uint8_t gm_cm4a27v05go[10] __attribute__((aligned(1)));
extern const uint8_t gm_cm5m7feu2p0[7] __attribute__((aligned(1)));
extern const uint8_t gm_cm5p6qi1orb[12] __attribute__((aligned(1)));
extern const uint8_t gm_cm5uv3u8od5[16] __attribute__((aligned(1)));
extern const uint8_t gm_cm7k8v105sj[1] __attribute__((aligned(4)));
extern const uint8_t gm_cm8f8u8bf82[17] __attribute__((aligned(1)));
extern const uint8_t gm_cm9gvq5uria[7] __attribute__((aligned(1)));
extern const uint8_t gm_cmdcrpgn3bo[6] __attribute__((aligned(1)));
extern const uint8_t gm_cme16fo4ff0[16] __attribute__((aligned(1)));
extern const uint8_t gm_cmgcaocfubk[13] __attribute__((aligned(1)));
extern const uint8_t gm_cmguq17b7s7[12] __attribute__((aligned(1)));
extern const uint8_t gm_cmh806v11do[11] __attribute__((aligned(1)));
extern const uint8_t gm_cmhd2ru7hv5[16] __attribute__((aligned(1)));
extern const uint8_t gm_cmhi8h8pi3j[16] __attribute__((aligned(1)));
extern const uint8_t gm_cmi8s8ebrne[15] __attribute__((aligned(1)));
extern const uint8_t gm_cmj4bf044v6[10] __attribute__((aligned(1)));
extern const uint8_t gm_cmjb7q9k4q2[16] __attribute__((aligned(1)));
extern const uint8_t gm_cmlqnhes742[11] __attribute__((aligned(1)));
extern const uint8_t gm_cmmekm3sumt[14] __attribute__((aligned(1)));
extern const uint8_t gm_cmobj7nr193[8] __attribute__((aligned(1)));
extern const uint8_t gm_cmrktuq9fk8[11] __attribute__((aligned(1)));
extern const uint8_t gm_cmt4hs1n9pv[16] __attribute__((aligned(1)));
extern const uint8_t gm_cmvbnb4kg1f[8] __attribute__((aligned(1)));
extern const uint8_t gm_cmvt5u3sd4u[21] __attribute__((aligned(1)));
extern const uint8_t gm_cn4ndrap0bi[10] __attribute__((aligned(1)));
extern const uint8_t gm_cn5plcn8cor[18] __attribute__((aligned(1)));
extern const uint8_t gm_cn6da03bs2o[13] __attribute__((aligned(1)));
extern const uint8_t gm_cn6gd449atc[11] __attribute__((aligned(1)));
extern const uint8_t gm_cn83ooj5t83[11] __attribute__((aligned(1)));
extern const uint8_t gm_cn8n2qm0ajc[17] __attribute__((aligned(1)));
extern const uint8_t gm_cnamebndh0u[17] __attribute__((aligned(1)));
extern const uint8_t gm_cnbt0kfagfe[2] __attribute__((aligned(1)));
extern const uint8_t gm_cnc4i9it772[18] __attribute__((aligned(1)));
extern const uint8_t gm_cngesac9cku[20] __attribute__((aligned(1)));
extern const uint8_t gm_cniepoj9ig5[17] __attribute__((aligned(1)));
extern const uint8_t gm_cniil8gupl1[19] __attribute__((aligned(1)));
extern const uint8_t gm_cnkg4pj33ln[1] __attribute__((aligned(1)));
extern const uint8_t gm_cno2s0kkpde[18] __attribute__((aligned(1)));
extern const uint8_t gm_cnp9jkm5cj5[9] __attribute__((aligned(1)));
extern const uint8_t gm_cnsmbqmon0s[13] __attribute__((aligned(1)));
extern const uint8_t gm_cnu26n7o35k[16] __attribute__((aligned(1)));
extern const uint8_t gm_cnvjls9d7bs[13] __attribute__((aligned(1)));
extern const uint8_t gm_co0lav2s4h6[15] __attribute__((aligned(1)));
extern const uint8_t gm_co12fctq0tb[12] __attribute__((aligned(1)));
extern const uint8_t gm_co12tk7qq1v[22] __attribute__((aligned(1)));
extern const uint8_t gm_co2ebah0n26[10] __attribute__((aligned(1)));
extern const uint8_t gm_co300n22dhd[12] __attribute__((aligned(1)));
extern const uint8_t gm_co7a0t2ianm[18] __attribute__((aligned(1)));
extern const uint8_t gm_co7l50u3jj8[12] __attribute__((aligned(1)));
extern const uint8_t gm_co8acrorhd4[15] __attribute__((aligned(1)));
extern const uint8_t gm_co8qcs2tfgl[11] __attribute__((aligned(1)));
extern const uint8_t gm_coc0hr9geeu[13] __attribute__((aligned(1)));
extern const uint8_t gm_cocimneg8lt[15] __attribute__((aligned(1)));
extern const uint8_t gm_codi43tk0bv[15] __attribute__((aligned(1)));
extern const uint8_t gm_codo993hiud[14] __attribute__((aligned(1)));
extern const uint8_t gm_coe20srv9mq[11] __attribute__((aligned(1)));
extern const uint8_t gm_coeovpdckud[2] __attribute__((aligned(1)));
extern const uint8_t gm_cofdnqtvb40[18] __attribute__((aligned(1)));
extern const uint8_t gm_cohno7l1i38[6] __attribute__((aligned(1)));
extern const uint8_t gm_coj4e44iml2[13] __attribute__((aligned(1)));
extern const uint8_t gm_cojsnepuc9r[17] __attribute__((aligned(1)));
extern const uint8_t gm_com2sfco4sn[10] __attribute__((aligned(1)));
extern const uint8_t gm_coo5ah4mgut[17] __attribute__((aligned(1)));
extern const uint8_t gm_cos4i51m3eh[4] __attribute__((aligned(1)));
extern const uint8_t gm_cotqdal1bh8[14] __attribute__((aligned(1)));
extern const uint8_t gm_cp085rd6mcr[18] __attribute__((aligned(1)));
extern const gm_cp0utnbgndu_t gm_cp0utnbgndu[1] __attribute__((aligned(8)));
extern const uint8_t gm_cp10508qfq2[9] __attribute__((aligned(1)));
extern const uint8_t gm_cp1ml2gmkqk[10] __attribute__((aligned(1)));
extern const uint8_t gm_cp3vdr1lhrm[3] __attribute__((aligned(1)));
extern const uint8_t gm_cp59ff0uslb[12] __attribute__((aligned(1)));
extern const gm_cp6e9le2s3b_t gm_cp6e9le2s3b[1] __attribute__((aligned(8)));
extern const uint8_t gm_cp8j3f4vfok[17] __attribute__((aligned(1)));
extern const uint8_t gm_cpe457atvr4[8] __attribute__((aligned(1)));
extern const gm_cphj36bitbq_t gm_cphj36bitbq[1] __attribute__((aligned(8)));
extern const uint8_t gm_cphqntrjqsh[17] __attribute__((aligned(1)));
extern const uint8_t gm_cpi9n8ms3ie[4] __attribute__((aligned(1)));
extern const uint8_t gm_cpnd3779jd1[17] __attribute__((aligned(1)));
extern const uint8_t gm_cpo19l5l730[13] __attribute__((aligned(1)));
extern const uint8_t gm_cpo36c5k6u3[10] __attribute__((aligned(1)));
extern const uint8_t gm_cpoc1jm9jhi[21] __attribute__((aligned(1)));
extern const uint8_t gm_cpohq06is81[18] __attribute__((aligned(1)));
extern const uint8_t gm_cpooulh247t[15] __attribute__((aligned(1)));
extern const uint8_t gm_cppfkdtecp7[21] __attribute__((aligned(1)));
extern const uint8_t gm_cpqnu0bp8dh[11] __attribute__((aligned(1)));
extern const uint8_t gm_cpro33tbbgd[23] __attribute__((aligned(1)));
extern const uint8_t gm_cprvcg6klt5[7] __attribute__((aligned(1)));
extern const uint8_t gm_cq0g9g7b87f[9] __attribute__((aligned(1)));
extern const uint8_t gm_cq0ugh8fbun[12] __attribute__((aligned(1)));
extern const uint8_t gm_cq11i14n72r[11] __attribute__((aligned(1)));
extern const uint8_t gm_cq2rjg8bcgf[15] __attribute__((aligned(1)));
extern const uint8_t gm_cq4c6lulbr0[8] __attribute__((aligned(1)));
extern const uint8_t gm_cq5ns89kq25[17] __attribute__((aligned(1)));
extern const uint8_t gm_cq8smm747r5[2] __attribute__((aligned(1)));
extern const uint8_t gm_cq9lk6ce28a[4] __attribute__((aligned(1)));
extern const uint8_t gm_cqceltuddm0[14] __attribute__((aligned(1)));
extern const uint8_t gm_cqcti7qn63p[15] __attribute__((aligned(1)));
extern const uint8_t gm_cqetdm4f2br[23] __attribute__((aligned(1)));
extern const uint8_t gm_cqh4699ohp1[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqj3h32qp55[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqnivl03sg1[11] __attribute__((aligned(1)));
extern const uint8_t gm_cqnninjtgt8[13] __attribute__((aligned(1)));
extern const uint8_t gm_cqo01p5btci[9] __attribute__((aligned(1)));
extern const uint8_t gm_cqp4offm69h[14] __attribute__((aligned(1)));
extern const uint8_t gm_cqp6nkhovef[16] __attribute__((aligned(1)));
extern const uint8_t gm_cqq41hlun1j[5] __attribute__((aligned(1)));
extern const uint8_t gm_cr19rp2pu2o[17] __attribute__((aligned(1)));
extern const uint8_t gm_cr3fvch8d5h[24] __attribute__((aligned(1)));
extern const uint8_t gm_cr49p6dqbmc[6] __attribute__((aligned(1)));
extern const uint8_t gm_cr5bmkir673[11] __attribute__((aligned(1)));
extern const uint8_t gm_cr6pbl1t9dp[25] __attribute__((aligned(1)));
extern const uint8_t gm_cr79bbiln50[10] __attribute__((aligned(1)));
extern const uint8_t gm_cr7kc7h0bec[15] __attribute__((aligned(1)));
extern const uint8_t gm_cr7t18acp76[17] __attribute__((aligned(1)));
extern const uint8_t gm_cr8vi7458l3[5] __attribute__((aligned(1)));
extern const uint8_t gm_cr9jqogaqm3[7] __attribute__((aligned(1)));
extern const uint8_t gm_cra8v4fl851[14] __attribute__((aligned(1)));
extern const uint8_t gm_crej2ohjnm6[17] __attribute__((aligned(1)));
extern const uint8_t gm_crfg5jsqrn8[11] __attribute__((aligned(1)));
extern const uint8_t gm_crgteoiqj1o[16] __attribute__((aligned(1)));
extern const uint8_t gm_crj95gb2abp[24] __attribute__((aligned(1)));
extern const uint8_t gm_crkhkm5gl4u[9] __attribute__((aligned(1)));
extern const uint8_t gm_crp82p23r50[10] __attribute__((aligned(1)));
extern const uint8_t gm_crpjetb3i6v[13] __attribute__((aligned(1)));
extern const uint8_t gm_crqfm6dv4nn[10] __attribute__((aligned(1)));
extern const uint8_t gm_crqmh0pj3nl[15] __attribute__((aligned(1)));
extern const uint8_t gm_crqv76p87h5[15] __attribute__((aligned(1)));
extern const uint8_t gm_crs64s6ltrq[7] __attribute__((aligned(1)));
extern const uint8_t gm_crvhai9iag7[35] __attribute__((aligned(1)));
extern const uint8_t gm_crvu2shlnv1[13] __attribute__((aligned(1)));
extern const uint8_t gm_cs1a6hpb4tl[9] __attribute__((aligned(1)));
extern const uint8_t gm_cs2roo8gi9d[18] __attribute__((aligned(1)));
extern const uint8_t gm_cs3r3u3eelc[6] __attribute__((aligned(1)));
extern const uint8_t gm_cs5feb7nj6r[3] __attribute__((aligned(1)));
extern const uint8_t gm_cs6bk95fvm6[9] __attribute__((aligned(1)));
extern const uint8_t gm_csdhlae5kjl[7] __attribute__((aligned(1)));
extern const uint8_t gm_cseahj13him[13] __attribute__((aligned(1)));
extern const uint8_t gm_csf4qrhmdni[11] __attribute__((aligned(1)));
extern const uint8_t gm_csfneisrro6[21] __attribute__((aligned(1)));
extern const uint8_t gm_csfuo2op2sa[20] __attribute__((aligned(1)));
extern const uint8_t gm_csjrab7nv2g[11] __attribute__((aligned(1)));
extern const uint8_t gm_cskgkbfke8r[7] __attribute__((aligned(1)));
extern const uint8_t gm_csl6nbh2hh1[17] __attribute__((aligned(1)));
extern const uint8_t gm_cslqsna8854[10] __attribute__((aligned(1)));
extern const uint8_t gm_csoii12j71c[5] __attribute__((aligned(1)));
extern const uint8_t gm_csoo46ni5as[14] __attribute__((aligned(1)));
extern const uint8_t gm_csrbo0nidah[15] __attribute__((aligned(1)));
extern const uint8_t gm_csrjh9b8l26[9] __attribute__((aligned(1)));
extern const uint8_t gm_cst7v2er9ak[15] __attribute__((aligned(1)));
extern const uint8_t gm_cstj5oe66l1[15] __attribute__((aligned(1)));
extern const uint8_t gm_csvra0rbkqr[14] __attribute__((aligned(1)));
extern const uint8_t gm_ct02tar5td6[17] __attribute__((aligned(1)));
extern const uint8_t gm_ct08ni3bht0[16] __attribute__((aligned(1)));
extern const uint8_t gm_ct1f6lcqdii[1] __attribute__((aligned(1)));
extern const uint8_t gm_ct1fm60hrci[4] __attribute__((aligned(1)));
extern const uint8_t gm_ct5tfs7kccj[12] __attribute__((aligned(1)));
extern const uint8_t gm_ct770702kot[9] __attribute__((aligned(1)));
extern const uint8_t gm_ct7mtvph9k9[21] __attribute__((aligned(1)));
extern const uint8_t gm_ct8bc202pk9[17] __attribute__((aligned(1)));
extern const uint8_t gm_cta950vo3bk[12] __attribute__((aligned(1)));
extern const uint8_t gm_ctaes9lgc8o[5] __attribute__((aligned(1)));
extern const uint8_t gm_ctd04q6g9fu[16] __attribute__((aligned(1)));
extern const uint8_t gm_ctdb652f9m9[14] __attribute__((aligned(1)));
extern const gm_ctdm11uuaj6_t gm_ctdm11uuaj6[1] __attribute__((aligned(8)));
extern const uint8_t gm_cted46sq8io[16] __attribute__((aligned(1)));
extern const uint8_t gm_cteeibe7rp7[11] __attribute__((aligned(1)));
extern const uint8_t gm_cti8kmh5jp9[12] __attribute__((aligned(1)));
extern const uint8_t gm_ctifs5br4ut[14] __attribute__((aligned(1)));
extern const uint8_t gm_ctk1079vprs[17] __attribute__((aligned(1)));
extern const uint8_t gm_ctl3huljb66[14] __attribute__((aligned(1)));
extern const uint8_t gm_ctlupmqng6n[8] __attribute__((aligned(1)));
extern const uint8_t gm_ctml5u5v0b6[12] __attribute__((aligned(1)));
extern const uint8_t gm_ctn7jon5qtm[26] __attribute__((aligned(1)));
extern const uint8_t gm_ctpnchchr9h[8] __attribute__((aligned(1)));
extern const uint8_t gm_ctq2uvkkaah[15] __attribute__((aligned(1)));
extern const uint8_t gm_ctqfs7gq3sv[11] __attribute__((aligned(1)));
extern const uint8_t gm_ctqglr1ctes[15] __attribute__((aligned(1)));
extern const uint8_t gm_ctrbvuj0v5h[17] __attribute__((aligned(1)));
extern const uint8_t gm_ctrudjfeksb[6] __attribute__((aligned(1)));
extern const uint8_t gm_cttkt452id7[8] __attribute__((aligned(1)));
extern const uint8_t gm_ctv7m0ne433[13] __attribute__((aligned(1)));
extern const uint8_t gm_cu04o97732p[7] __attribute__((aligned(1)));
extern const uint8_t gm_cu0b9l65c0v[1] __attribute__((aligned(1)));
extern const uint8_t gm_cu2h5lu905q[10] __attribute__((aligned(1)));
extern const uint8_t gm_cu438dpvro3[6] __attribute__((aligned(1)));
extern const uint8_t gm_cu57rfimv2d[15] __attribute__((aligned(1)));
extern const uint8_t gm_cu7p5pekdh7[10] __attribute__((aligned(1)));
extern const uint8_t gm_cu7p6hcki3r[12] __attribute__((aligned(1)));
extern const uint8_t gm_cu81pnktdq7[6] __attribute__((aligned(1)));
extern const uint8_t gm_cub2e76kk44[18] __attribute__((aligned(1)));
extern const uint8_t gm_cuccpjtg72g[17] __attribute__((aligned(1)));
extern const uint8_t gm_cuchprs93th[22] __attribute__((aligned(1)));
extern const uint8_t gm_cufc6qc1etv[14] __attribute__((aligned(1)));
extern const uint8_t gm_cug972br2ci[15] __attribute__((aligned(1)));
extern const uint8_t gm_cuh831l01nh[11] __attribute__((aligned(1)));
extern const uint8_t gm_cujl0miu8ut[13] __attribute__((aligned(1)));
extern const uint8_t gm_culmm9b6f77[5] __attribute__((aligned(1)));
extern const uint8_t gm_culvm9nfc5b[7] __attribute__((aligned(1)));
extern const uint8_t gm_cuoub42m7hr[13] __attribute__((aligned(1)));
extern const uint8_t gm_cuqnmtudt5v[18] __attribute__((aligned(1)));
extern const uint8_t gm_curl1hml7rm[14] __attribute__((aligned(1)));
extern const uint8_t gm_cuv6pqgi5rj[23] __attribute__((aligned(1)));
extern const uint8_t gm_cuvjh29r7mm[12] __attribute__((aligned(1)));
extern const uint8_t gm_cv0s60hn8q1[24] __attribute__((aligned(1)));
extern const uint8_t gm_cv22jstl3ts[23] __attribute__((aligned(1)));
extern const uint8_t gm_cv2ltdsifg0[13] __attribute__((aligned(1)));
extern const uint8_t gm_cv5hr3rc9ia[14] __attribute__((aligned(1)));
extern const uint8_t gm_cv5uapv4pvd[11] __attribute__((aligned(1)));
extern const uint8_t gm_cv6seq4qkcj[11] __attribute__((aligned(1)));
extern const uint8_t gm_cv6va86o2h7[17] __attribute__((aligned(1)));
extern const uint8_t gm_cv7qlasnev6[14] __attribute__((aligned(1)));
extern const uint8_t gm_cv85als48bd[14] __attribute__((aligned(1)));
extern const uint8_t gm_cv89o545o3t[13] __attribute__((aligned(1)));
extern const uint8_t gm_cvbhmfcqldr[7] __attribute__((aligned(1)));
extern const uint8_t gm_cvbmkdtloor[16] __attribute__((aligned(1)));
extern const uint8_t gm_cvd9iibndoh[13] __attribute__((aligned(1)));
extern const uint8_t gm_cvdbi5naqlc[10] __attribute__((aligned(1)));
extern const uint8_t gm_cvgtb0olmrl[22] __attribute__((aligned(1)));
extern const uint8_t gm_cvj7qik170q[10] __attribute__((aligned(1)));
extern const uint8_t gm_cvjja6hm2dq[8] __attribute__((aligned(1)));
extern const uint8_t gm_cvkojo8s6ba[17] __attribute__((aligned(1)));
extern const uint8_t gm_cvkvo4pf3ao[13] __attribute__((aligned(1)));
extern const uint8_t gm_cvqpvclet3c[12] __attribute__((aligned(1)));
extern const uint8_t gm_cvqtuookrqu[15] __attribute__((aligned(1)));
extern const uint8_t gm_cvrs0oi3mqj[16] __attribute__((aligned(1)));
extern const uint8_t gm_cvs6vo5jdf4[10] __attribute__((aligned(1)));
extern const uint8_t gm_cvsg3cknu58[20] __attribute__((aligned(1)));
extern void *const gm_hl59qhlpefb8[];
extern void *const gm_hl7d1ngb2j81[];
extern void *const gm_hl8de5ej964s[];
extern void *const gm_hl8ku8seu99d_sso7d0d[];
extern void *const gm_hl9bmn1epi5r_sso7d0d[];
extern void *const gm_hlah2egrpmbv[];
extern void *const gm_hlarg5d6lq9s_sso7d0d[];
extern void *const gm_hlucu919n5n4[];
extern const gm_k11oab1ggqf_t gm_k11oab1ggqf[1] __attribute__((aligned(8)));
extern const gm_k3fi6v0k8sr_t gm_k3fi6v0k8sr[1] __attribute__((aligned(8)));
extern const gm_k3id17vjpra_t gm_k3id17vjpra[1] __attribute__((aligned(8)));
extern const gm_k5e1r4pi5oj_t gm_k5e1r4pi5oj[1] __attribute__((aligned(8)));
extern const gm_k65opt6g4vq_t gm_k65opt6g4vq[1] __attribute__((aligned(8)));
extern const gm_k75ddu6h5hv_t gm_k75ddu6h5hv[1] __attribute__((aligned(8)));
extern const gm_k93ip4f9vku_t gm_k93ip4f9vku[1] __attribute__((aligned(8)));
extern const gm_kb2go92uedh_t gm_kb2go92uedh[1] __attribute__((aligned(8)));
extern const gm_kbjuehk73tp_t gm_kbjuehk73tp[1] __attribute__((aligned(8)));
extern const gm_kegkt72eebj_t gm_kegkt72eebj[1] __attribute__((aligned(8)));
extern const gm_kfm1qbbcsmt_t gm_kfm1qbbcsmt[1] __attribute__((aligned(8)));
extern const gm_kftmvu8ec95_t gm_kftmvu8ec95[1] __attribute__((aligned(8)));
extern const gm_khk00gk8s5j_t gm_khk00gk8s5j[1] __attribute__((aligned(8)));
extern const gm_kihe7gkku11_t gm_kihe7gkku11[1] __attribute__((aligned(8)));
extern const gm_kjqpf95jhcm_t gm_kjqpf95jhcm[1] __attribute__((aligned(8)));
extern const gm_kjqtme9m883_t gm_kjqtme9m883[1] __attribute__((aligned(8)));
extern const gm_kk5ukl25cch_t gm_kk5ukl25cch[1] __attribute__((aligned(8)));
extern const gm_kkficfa4906_t gm_kkficfa4906[1] __attribute__((aligned(8)));
extern const gm_klgvvagp4ub_t gm_klgvvagp4ub[1] __attribute__((aligned(8)));
extern const gm_kmjl5rl264s_t gm_kmjl5rl264s[1] __attribute__((aligned(8)));
extern const gm_kmnip3ksasl_t gm_kmnip3ksasl[1] __attribute__((aligned(8)));
extern const gm_knd9t7rk4d2_t gm_knd9t7rk4d2[1] __attribute__((aligned(8)));
extern const gm_kq9hk6r9m7a_t gm_kq9hk6r9m7a[1] __attribute__((aligned(8)));
extern const gm_ks02qmb23ct_t gm_ks02qmb23ct[1] __attribute__((aligned(8)));
extern const gm_kuq117q63ko_t gm_kuq117q63ko[1] __attribute__((aligned(8)));
extern const gm_kurhtg5s6of_t gm_kurhtg5s6of[1] __attribute__((aligned(8)));
extern const gm_kvki9q68d6f_t gm_kvki9q68d6f[1] __attribute__((aligned(8)));
extern const uint8_t gm_s000up2l16pib[9];
extern const uint8_t gm_s01k0p56k10gk[29];
extern const uint8_t gm_s02aodrl2fpra[12];
extern const uint8_t gm_s064stgnpegia[23];
extern const uint8_t gm_s07uhsrd798kj[9];
extern const uint8_t gm_s0a4j68jvngao[23];
extern const uint8_t gm_s0b795193rvs2[7];
extern const uint8_t gm_s0cf8090s33vc[30];
extern const uint8_t gm_s0dhnude2n5fe[8];
extern const uint8_t gm_s0eudsv4chfi5[44];
extern const uint8_t gm_s0hcm1974rbe7[34];
extern const uint8_t gm_s0k04b3r99uqd[10];
extern const uint8_t gm_s0kbj4moi16fu[16];
extern const uint8_t gm_s0kf3vtbitlnb[58];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0m3gh47554ab[6];
extern const uint8_t gm_s0s3f0v5p7674[27];
extern const uint8_t gm_s0t5omnh472sf[21];
extern const uint8_t gm_s0ucactj6hj0a[4];
extern const uint8_t gm_s0ugop4l95o1j[6];
extern const uint8_t gm_s0uoh0jkm28kv[24];
extern const uint8_t gm_s12b39d0rgdtc[56];
extern const uint8_t gm_s12o1r7qdgr7d[32];
extern const uint8_t gm_s13jru0todls1[38];
extern const uint8_t gm_s19069udlvhni[9];
extern const uint8_t gm_s199bfpbr16jo[44];
extern const uint8_t gm_s19d3jvdogm6m[7];
extern const uint8_t gm_s1af5e7vkvjv9[8];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1dtaqo1hke8j[40];
extern const uint8_t gm_s1eo6mkdbgh2b[38];
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s1g69u68g0ra5[3];
extern const uint8_t gm_s1gm12po6spua[18];
extern const uint8_t gm_s1jkh3mpunvd6[64];
extern const uint8_t gm_s1lh34nabv9g2[5];
extern const uint8_t gm_s1m38bo3naic1[8];
extern const uint8_t gm_s1o778dp7d59d[43];
extern const uint8_t gm_s1p0thm43h6d6[21];
extern const uint8_t gm_s1r58jmps9mcc[7];
extern const uint8_t gm_s1smed2pig5ts[35];
extern const uint8_t gm_s1vcu5tk6vbma[67];
extern const uint8_t gm_s1vlc7kpvelfb[25];
extern const uint8_t gm_s2053hhvf16fm[2];
extern const uint8_t gm_s21hldp50but8[3];
extern const uint8_t gm_s2470an4q44lj[25];
extern const uint8_t gm_s24s9g8r9gc0v[7];
extern const uint8_t gm_s268n7l3tugli[6];
extern const uint8_t gm_s273937kcgkuc[27];
extern const uint8_t gm_s279prgpe3e6k[74];
extern const uint8_t gm_s283bs8hsleb3[9];
extern const uint8_t gm_s29avse796bo5[18];
extern const uint8_t gm_s2amdbjqrjj0r[19];
extern const uint8_t gm_s2bnc7q68giqi[17];
extern const uint8_t gm_s2c5ns5u9qs90[35];
extern const uint8_t gm_s2cuflhqkkuaq[2];
extern const uint8_t gm_s2dog0ijtvmd2[32];
extern const uint8_t gm_s2ef11ime8o01[42];
extern const uint8_t gm_s2kvk8bnjk52t[12];
extern const uint8_t gm_s2lkj0o284c6i[105];
extern const uint8_t gm_s2lvi3hi0vkjl[30];
extern const uint8_t gm_s2m4r2316r14d[11];
extern const uint8_t gm_s2n2lt307s79e[40];
extern const uint8_t gm_s2ogeh8fp9da3[12];
extern const uint8_t gm_s2okn0skhqnvu[32];
extern const uint8_t gm_s2sfjihvaabi3[9];
extern const uint8_t gm_s2u46tincrqmv[25];
extern const uint8_t gm_s2u7k18iev3v2[4];
extern const uint8_t gm_s3123vvv2kgff[20];
extern const uint8_t gm_s31g9ftlb6lgj[11];
extern const uint8_t gm_s32blj9c3tc60[11];
extern const uint8_t gm_s32rhj249n222[10];
extern const uint8_t gm_s33ft5ck7snhl[4];
extern const uint8_t gm_s33h2lce46bnm[9];
extern const uint8_t gm_s36bsep98mdo7[26];
extern const uint8_t gm_s38cjdjl7n99k[10];
extern const uint8_t gm_s39jha51ulivf[27];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s3hb2q98sfsao[5];
extern const uint8_t gm_s3jflb7gdk32k[32];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3p65h6c1goi8[8];
extern const uint8_t gm_s3plkb3in5251[9];
extern const uint8_t gm_s3pmm119d0kjq[16];
extern const uint8_t gm_s3qu37je1jc8f[46];
extern const uint8_t gm_s3ss0hcg1h7js[7];
extern const uint8_t gm_s3t2d4i4t34ct[74];
extern const uint8_t gm_s3tacjdl2ciei[13];
extern const uint8_t gm_s3tr540lff6s6[11];
extern const uint8_t gm_s41047ga9d9tq[26];
extern const uint8_t gm_s418vrbemh247[49];
extern const uint8_t gm_s41uc8v0dkl4a[15];
extern const uint8_t gm_s463po27vtmnn[15];
extern const uint8_t gm_s46ki8g7j9f6v[6];
extern const uint8_t gm_s47db08p2n3lj[3];
extern const uint8_t gm_s489g6hodd4uq[44];
extern const uint8_t gm_s48hq6ubqo1rd[10];
extern const uint8_t gm_s48vlq6lddb8m[29];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4acc6d5101lp[45];
extern const uint8_t gm_s4d5pv75sd90c[5];
extern const uint8_t gm_s4dgh055v8im1[43];
extern const uint8_t gm_s4g35ls4ma80g[13];
extern const uint8_t gm_s4gvifbueprbp[17];
extern const uint8_t gm_s4hf5j4eu72mv[66];
extern const uint8_t gm_s4hj0beu8p6ao[27];
extern const uint8_t gm_s4hv5fsmnuq3r[15];
extern const uint8_t gm_s4lmdtjb9rnah[70];
extern const uint8_t gm_s4m4ttv1faeb1[175];
extern const uint8_t gm_s4pk73sg6h8qk[6];
extern const uint8_t gm_s4tgvb7s2dbuj[20];
extern const uint8_t gm_s4v9747a9b85a[11];
extern const uint8_t gm_s50dsa6gnckl9[27];
extern const uint8_t gm_s50nhpl9b11lk[21];
extern const uint8_t gm_s527dqlmmaier[6];
extern const uint8_t gm_s52bclt1m0fbl[76];
extern const uint8_t gm_s55ccd7do7rbs[11];
extern const uint8_t gm_s57ct9vc6npm4[7];
extern const uint8_t gm_s592b618tctb1[15];
extern const uint8_t gm_s5am6q24h0f63[11];
extern const uint8_t gm_s5bj0g5l66kjo[43];
extern const uint8_t gm_s5cbc2v9e254r[37];
extern const uint8_t gm_s5cfou479ljhn[29];
extern const uint8_t gm_s5cic055ustnv[28];
extern const uint8_t gm_s5el4up5fp2qc[45];
extern const uint8_t gm_s5f9u0o3duhns[13];
extern const uint8_t gm_s5gkjub7hejc1[9];
extern const uint8_t gm_s5rqsv8c71bds[11];
extern const uint8_t gm_s5t8djk5cpdau[21];
extern const uint8_t gm_s5vakuk6ui4kj[9];
extern const uint8_t gm_s5ve9r6iab8ga[26];
extern const uint8_t gm_s5veo86cvpdae[86];
extern const uint8_t gm_s60adpphft7s5[5];
extern const uint8_t gm_s61i2o7ldibjh[35];
extern const uint8_t gm_s61jd5hctkcmt[38];
extern const uint8_t gm_s63011l92pvfr[40];
extern const uint8_t gm_s63e7t279sbjq[47];
extern const uint8_t gm_s63sdk1k9i999[49];
extern const uint8_t gm_s64fvfprf3827[63];
extern const uint8_t gm_s6899ib4u9fpt[24];
extern const uint8_t gm_s6cmbp3c9g09j[61];
extern const uint8_t gm_s6g2mpli2mu72[11];
extern const uint8_t gm_s6k4mmivia1qn[65];
extern const uint8_t gm_s6khfdbr5aof9[34];
extern const uint8_t gm_s6mmuahmmssv6[17];
extern const uint8_t gm_s6oom4f88nlt6[27];
extern const uint8_t gm_s6pgabt9io52p[132];
extern const uint8_t gm_s6rbdi4l8b3ii[18];
extern const uint8_t gm_s6rj805fm39qm[65];
extern const uint8_t gm_s6u49d04cqlg1[17];
extern const uint8_t gm_s6vghnf0vdf2t[51];
extern const uint8_t gm_s70j71mp70pdq[14];
extern const uint8_t gm_s71f9mnst8dn2[58];
extern const uint8_t gm_s728r94nhd6fa[14];
extern const uint8_t gm_s72c6fd4d79tp[13];
extern const uint8_t gm_s76ekntop342o[8];
extern const uint8_t gm_s783a88c5t0ve[67];
extern const uint8_t gm_s78naq2blbmbt[32];
extern const uint8_t gm_s797e8kr2a9qh[14];
extern const uint8_t gm_s7an5gtrdgen2[14];
extern const uint8_t gm_s7b8bvi5kqaqt[7];
extern const uint8_t gm_s7ed59qo09cfg[41];
extern const uint8_t gm_s7fdjhp9ga5oo[8];
extern const uint8_t gm_s7m3rbk4l87ah[15];
extern const uint8_t gm_s7mfvroqmll1f[3];
extern const uint8_t gm_s7qcnd652ae6d[25];
extern const uint8_t gm_s7vsglhtothlr[3];
extern const uint8_t gm_s816n04ro16nc[48];
extern const uint8_t gm_s81csu1l86dmv[52];
extern const uint8_t gm_s81f5igr577he[14];
extern const uint8_t gm_s81l5nfn343vd[49];
extern const uint8_t gm_s82t513eteqi5[8];
extern const uint8_t gm_s83ogp76air6q[58];
extern const uint8_t gm_s86kdga2ul6h4[9];
extern const uint8_t gm_s87isqt5t284q[9];
extern const uint8_t gm_s87p55h1isc6m[6];
extern const uint8_t gm_s89gtqa9dnss0[35];
extern const uint8_t gm_s8d2alh114kri[15];
extern const uint8_t gm_s8do5bq6atbr2[188];
extern const uint8_t gm_s8g92mbmiiva2[48];
extern const uint8_t gm_s8hq2tm3h52ak[115];
extern const uint8_t gm_s8jclq8b6mi27[17];
extern const uint8_t gm_s8l22p9l388io[67];
extern const uint8_t gm_s8l7qb8s3942u[35];
extern const uint8_t gm_s8m12els4res5[26];
extern const uint8_t gm_s8o6lm1cn4eo5[3];
extern const uint8_t gm_s8p032eorpf80[3];
extern const uint8_t gm_s8ps5ka0vnf6d[42];
extern const uint8_t gm_s8qkarceaerkr[22];
extern const uint8_t gm_s8sgunk80orlb[26];
extern const uint8_t gm_s8tpbnbnrd7np[36];
extern const uint8_t gm_s8u62e7lr2m4s[13];
extern const uint8_t gm_s8vthjuk0el8j[63];
extern const uint8_t gm_s903nhsp8hiug[14];
extern const uint8_t gm_s91vt5u8rghg3[3];
extern const uint8_t gm_s92n4v7htp6pi[11];
extern const uint8_t gm_s93tg822331tb[6];
extern const uint8_t gm_s96j6o9smoqdu[8];
extern const uint8_t gm_s99clmuhr185q[115];
extern const uint8_t gm_s9dh9d8gs6a16[9];
extern const uint8_t gm_s9dudft75oi1c[33];
extern const uint8_t gm_s9eqqrnq18n3l[31];
extern const uint8_t gm_s9g30d9lksra5[3];
extern const uint8_t gm_s9gk1b0ve64mt[10];
extern const uint8_t gm_s9h0c99c5auht[3];
extern const uint8_t gm_s9h8lp3gkedth[29];
extern const uint8_t gm_s9i2ld3a42lap[8];
extern const uint8_t gm_s9impgj2b5t1c[50];
extern const uint8_t gm_s9indmpqvpug4[58];
extern const uint8_t gm_s9k65bfq9n6l0[14];
extern const uint8_t gm_s9kgs0sqshjjc[52];
extern const uint8_t gm_s9kou5ia9uri9[6];
extern const uint8_t gm_s9m3j0a689sgs[15];
extern const uint8_t gm_s9m6kd6gec368[14];
extern const uint8_t gm_s9mgt1mkhtf42[6];
extern const uint8_t gm_s9n4tbq7h0urc[12];
extern const uint8_t gm_s9p1knha37i5h[27];
extern const uint8_t gm_s9p37ubghllhn[64];
extern const uint8_t gm_s9plc49bpv339[46];
extern const uint8_t gm_s9qjpsba9cv0i[10];
extern const uint8_t gm_s9rk6ipadg2pq[111];
extern const uint8_t gm_s9sjpa1f1m1tr[24];
extern const uint8_t gm_s9t6nopk40n6o[4];
extern const uint8_t gm_s9uf4t24m7c3t[31];
extern const uint8_t gm_s9vg8k4mbj38f[22];
extern const uint8_t gm_sa16a135q4am6[13];
extern const uint8_t gm_sa3k87epai61e[25];
extern const uint8_t gm_sa5s0jools6a2[9];
extern const uint8_t gm_sa6hsburhm4pn[9];
extern const uint8_t gm_sa7q2bqmn8lgb[9];
extern const uint8_t gm_sa8gjfvck9d40[30];
extern const uint8_t gm_sa8k1i3b5phk8[24];
extern const uint8_t gm_sa9e77lq9q04p[16];
extern const uint8_t gm_sab0u2o0ip808[40];
extern const uint8_t gm_sacb3se3fesb8[29];
extern const uint8_t gm_sadj3uigeodiu[29];
extern const uint8_t gm_saempncqkf91r[3];
extern const uint8_t gm_sagd3osht35og[13];
extern const uint8_t gm_sahd19pngn4vn[14];
extern const uint8_t gm_sahim4484f9l7[3];
extern const uint8_t gm_saiorleub0000[39];
extern const uint8_t gm_sak3h3rlsvn4o[10];
extern const uint8_t gm_sakd84ad205ot[4];
extern const uint8_t gm_salbpgh5m2h5m[15];
extern const uint8_t gm_salpeh0v5rqdf[8];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_saq8ri2pmi7o5[19];
extern const uint8_t gm_sarnmielr3qeu[83];
extern const uint8_t gm_sasea0sobfkrs[8];
extern const uint8_t gm_sat505mlqphna[26];
extern const uint8_t gm_sauu2s1pbjqsh[11];
extern const uint8_t gm_sb21gep34rmm9[36];
extern const uint8_t gm_sb3sf0ef436fi[40];
extern const uint8_t gm_sb4m5qm2daehm[22];
extern const uint8_t gm_sb5b70djeqhg8[16];
extern const uint8_t gm_sb5h01ig0b9oe[34];
extern const uint8_t gm_sb641udihu5hs[10];
extern const uint8_t gm_sb7e7uf3pvdko[26];
extern const uint8_t gm_sb8b1gf0gtt49[43];
extern const uint8_t gm_sb8qu1qqed6pt[85];
extern const uint8_t gm_sbbgtkch3q4n5[3];
extern const uint8_t gm_sbdfikdtgvq9q[28];
extern const uint8_t gm_sbht6tj2u5vfl[8];
extern const uint8_t gm_sbjuojbqo51av[36];
extern const uint8_t gm_sbl7p8tv4j986[17];
extern const uint8_t gm_sblomia8fb3mu[20];
extern const uint8_t gm_sbmtphtelgust[29];
extern const uint8_t gm_sbo7m36i0vhb6[78];
extern const uint8_t gm_sbo8mn3eri83c[23];
extern const uint8_t gm_sbqoiitqtfv75[11];
extern const uint8_t gm_sbtq9nj91tefv[10];
extern const uint8_t gm_sbu4asq8trfta[26];
extern const uint8_t gm_sbvadn8cpbom2[228];
extern const uint8_t gm_sbvi33ihvufj1[20];
extern const uint8_t gm_sbvo1o52epaqq[4];
extern const uint8_t gm_sc103i8mmkjaq[41];
extern const uint8_t gm_sc1nadatuanhc[5];
extern const uint8_t gm_sc2qutubarto1[24];
extern const uint8_t gm_sc46nvblu52f3[18];
extern const uint8_t gm_sc4t0u3ku1fbu[23];
extern const uint8_t gm_sc559v8etqgda[19];
extern const uint8_t gm_sc8m8o4i0jhrf[27];
extern const uint8_t gm_scai7a7ojvpjh[19];
extern const uint8_t gm_scavc1uf2hs8l[7];
extern const uint8_t gm_scc5n7285iivu[13];
extern const uint8_t gm_sccadmt684uri[23];
extern const uint8_t gm_scd1bb5dijnis[15];
extern const uint8_t gm_sce79e7st00ad[4];
extern const uint8_t gm_sces94jd5g5un[54];
extern const uint8_t gm_scgm14ju6d0p8[15];
extern const uint8_t gm_scgvr0isof71e[9];
extern const uint8_t gm_scl6o9c83k1ou[23];
extern const uint8_t gm_scllp0lpbljde[15];
extern const uint8_t gm_scobqq9qv6nnk[6];
extern const uint8_t gm_scp8gj1kjauec[29];
extern const uint8_t gm_scq06n33arhgv[5];
extern const uint8_t gm_scqqkvgm1j3cs[65];
extern const uint8_t gm_scrnhm4ha22vj[18];
extern const uint8_t gm_scrt7dkgq6215[10];
extern const uint8_t gm_scs1evojsik8q[4];
extern const uint8_t gm_scs3asa1395s7[6];
extern const uint8_t gm_scsdqfqbhsgef[11];
extern const uint8_t gm_scu5rtlf6n3dd[6];
extern const uint8_t gm_scul3jrbk8ki7[27];
extern const uint8_t gm_scvsibgrrt3sc[13];
extern const uint8_t gm_sd0ituivocm5s[56];
extern const uint8_t gm_sd2a8ckkfb013[26];
extern const uint8_t gm_sd2iiq8cuaks3[5];
extern const uint8_t gm_sd3gk7vifsfgq[12];
extern const uint8_t gm_sd5g4r2t5gcbk[25];
extern const uint8_t gm_sd5giovmg2s7p[17];
extern const uint8_t gm_sdak0upmjiivc[15];
extern const uint8_t gm_sdak257j1qgl8[6];
extern const uint8_t gm_sdbtbup89cn84[19];
extern const uint8_t gm_sddniufplfkku[66];
extern const uint8_t gm_sdealia24icjj[40];
extern const uint8_t gm_sdg7s5c89ve6u[64];
extern const uint8_t gm_sdhddtlu453l5[13];
extern const uint8_t gm_sdhlphf1ucpbo[18];
extern const uint8_t gm_sdl70rjr9en4m[16];
extern const uint8_t gm_sdle4vcf3dhti[3];
extern const uint8_t gm_sdm98dp52j8ep[16];
extern const uint8_t gm_sdnh9sm5pppq1[40];
extern const uint8_t gm_sdnsovsr4en9v[49];
extern const uint8_t gm_sdq66cp51pg1r[11];
extern const uint8_t gm_sdubr1na84odv[12];
extern const uint8_t gm_se08n5d1gngu7[5];
extern const uint8_t gm_se09jntm6upln[4];
extern const uint8_t gm_se0oi28sapu01[11];
extern const uint8_t gm_se13jtcddmk0l[3];
extern const uint8_t gm_se5r6p8tqdo82[31];
extern const uint8_t gm_se7oqjo2sonp9[9];
extern const uint8_t gm_seajfhgtfmhv7[12];
extern const uint8_t gm_seak1jbr9qmd1[9];
extern const uint8_t gm_sebk4v8jac58q[43];
extern const uint8_t gm_seflbetisd1ui[3];
extern const uint8_t gm_seg7e1ca8e64l[5];
extern const uint8_t gm_segm7or15hs5h[20];
extern const uint8_t gm_sei6ib477d1ds[4];
extern const uint8_t gm_sekdm5lqg7176[43];
extern const uint8_t gm_sekmurq2ua2sf[6];
extern const uint8_t gm_selegotc7ki4q[11];
extern const uint8_t gm_sennl2fjkcbdb[4];
extern const uint8_t gm_senuk3dngdds0[17];
extern const uint8_t gm_sepq106jdsjea[11];
extern const uint8_t gm_seqap6hh2h8p5[5];
extern const uint8_t gm_seqflfj3f0ftr[15];
extern const uint8_t gm_seqji52qmi3ea[4];
extern const uint8_t gm_sequ7jfvtub5t[10];
extern const uint8_t gm_serasf77ce9g3[52];
extern const uint8_t gm_sf022jqpe0964[11];
extern const uint8_t gm_sf4s1cqkb45ua[12];
extern const uint8_t gm_sf51sbqtper4f[74];
extern const uint8_t gm_sf9b70aed3bu1[21];
extern const uint8_t gm_sfbj6mbrj7v0j[33];
extern const uint8_t gm_sfd64654t3mov[63];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfgthqb4e3p1i[21];
extern const uint8_t gm_sfinup9etdjip[4];
extern const uint8_t gm_sfiqishktrbg2[27];
extern const uint8_t gm_sfjrpo4i6b0at[24];
extern const uint8_t gm_sfknvqdnjah7l[18];
extern const uint8_t gm_sfkqvfksmp538[15];
extern const uint8_t gm_sfm8ps2e26dh1[3];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfmhiir24r1j9[36];
extern const uint8_t gm_sfpdckbabsquc[18];
extern const uint8_t gm_sfpg6jsb3cfp6[23];
extern const uint8_t gm_sfs5rrntfu3mi[25];
extern const uint8_t gm_sfu0in59pituf[62];
extern const uint8_t gm_sfurr787jvkcg[6];
extern const uint8_t gm_sfusuld9q5ekv[44];
extern const uint8_t gm_sg0tidc1tpl0e[33];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg8a1r64kvpgo[3];
extern const uint8_t gm_sgc0gatbmtea3[13];
extern const uint8_t gm_sgc7crh43q9tj[6];
extern const uint8_t gm_sgd9tn7p5ihgk[10];
extern const uint8_t gm_sge2cgjaklnf2[5];
extern const uint8_t gm_sge6a56sqn6kj[21];
extern const uint8_t gm_sgemo27djo4kp[15];
extern const uint8_t gm_sgfogrdt8f9ab[10];
extern const uint8_t gm_sgfqei77bsia8[4];
extern const uint8_t gm_sggm36eg9tkga[10];
extern const uint8_t gm_sgim4levkdss9[78];
extern const uint8_t gm_sgjkgsqdq34nu[37];
extern const uint8_t gm_sgks95jf6fs73[21];
extern const uint8_t gm_sgli4lbivdt1d[38];
extern const uint8_t gm_sgls4l5hb5j8p[75];
extern const uint8_t gm_sgo00f0mafbnd[4];
extern const uint8_t gm_sgovtffcl93pk[15];
extern const uint8_t gm_sgq1v4nk059uv[10];
extern const uint8_t gm_sgq6hvrcda4sp[37];
extern const uint8_t gm_sgs7af5k634cn[11];
extern const uint8_t gm_sgu3j1te831tl[24];
extern const uint8_t gm_sguhoqhco0rfk[9];
extern const uint8_t gm_sh0rig5lqi6l2[43];
extern const uint8_t gm_sh1bhfq1aiqkg[6];
extern const uint8_t gm_sh1emun6fmppt[4];
extern const uint8_t gm_sh1scn6dg8mpr[14];
extern const uint8_t gm_sh364b0j6boh5[14];
extern const uint8_t gm_sh43ha2gokssk[18];
extern const uint8_t gm_sh5lbh5j6oqpf[36];
extern const uint8_t gm_sh75rh8dk51gf[12];
extern const uint8_t gm_sh80f3uu4sbhj[21];
extern const uint8_t gm_sh8houjk34evm[15];
extern const uint8_t gm_shao7tho03fkj[17];
extern const uint8_t gm_shdnhcpvptc1q[5];
extern const uint8_t gm_shg1pn1r3sjgi[13];
extern const uint8_t gm_shgjlb2nrn5fk[22];
extern const uint8_t gm_shhrbleiv8o3j[14];
extern const uint8_t gm_shjpff93a0f25[7];
extern const uint8_t gm_shmgu63rvoce3[36];
extern const uint8_t gm_shp2btrg6e14g[29];
extern const uint8_t gm_shpgcu8us1vm6[11];
extern const uint8_t gm_shq9t6lutffbf[4];
extern const uint8_t gm_shrelr880pj0m[7];
extern const uint8_t gm_sht1158338t3d[11];
extern const uint8_t gm_shtpq02jgbn96[81];
extern const uint8_t gm_shtrdthev5fjn[14];
extern const uint8_t gm_shttb5kqse295[12];
extern const uint8_t gm_shu6vhibjovbk[18];
extern const uint8_t gm_shv4snn6f8hcr[29];
extern const uint8_t gm_si5g6i1g2t846[47];
extern const uint8_t gm_si68mvbt2sjam[19];
extern const uint8_t gm_si698b9virvoh[7];
extern const uint8_t gm_si85rrmr85cok[12];
extern const uint8_t gm_siaeuo6l48ehh[15];
extern const uint8_t gm_siamquc19uikr[2];
extern const uint8_t gm_siapf4ssb1jv4[5];
extern const uint8_t gm_sibf0f5c3eevi[44];
extern const uint8_t gm_sic5vsema0r36[8];
extern const uint8_t gm_sic6g350stk7h[21];
extern const uint8_t gm_sicq0s9qknrke[25];
extern const uint8_t gm_siddm9qkt382a[15];
extern const uint8_t gm_sie82oc0ua5dm[3];
extern const uint8_t gm_sif9movmkfkm2[17];
extern const uint8_t gm_sifqqc9n3eem2[6];
extern const uint8_t gm_sihb07k8fk2nc[35];
extern const uint8_t gm_sii9tamh3vah6[32];
extern const uint8_t gm_sijd693t5ccnb[4];
extern const uint8_t gm_sil41urphp1ol[12];
extern const uint8_t gm_sio8t6i3tf974[11];
extern const uint8_t gm_sipfpcphbcub1[34];
extern const uint8_t gm_sipi0b0c6ms62[6];
extern const uint8_t gm_sirpcjgkmlehr[8];
extern const uint8_t gm_sisa53plcfedi[14];
extern const uint8_t gm_sisd1n433forg[52];
extern const uint8_t gm_sismsc98l6u4e[4];
extern const uint8_t gm_sisn94tbdoeof[65];
extern const uint8_t gm_sium1s93t7o1a[19];
extern const uint8_t gm_sivsapeh482sm[8];
extern const uint8_t gm_sj0e9fo4a625j[80];
extern const uint8_t gm_sj0ur1o7a5584[16];
extern const uint8_t gm_sj12hv62faph5[61];
extern const uint8_t gm_sj3lfuqd4f1np[37];
extern const uint8_t gm_sj590i96vb5mc[78];
extern const uint8_t gm_sj718thiqudru[10];
extern const uint8_t gm_sj83d90uvga1k[8];
extern const uint8_t gm_sj8jqb9ocvhbk[18];
extern const uint8_t gm_sj97id02v9fh3[6];
extern const uint8_t gm_sj9co2vp4uudk[13];
extern const uint8_t gm_sjcdr1cibbeq6[64];
extern const uint8_t gm_sjcocjnsa7u7g[85];
extern const uint8_t gm_sjdk7e5fs4top[6];
extern const uint8_t gm_sjgjjqhek1h0r[17];
extern const uint8_t gm_sji4vvsvb44qu[19];
extern const uint8_t gm_sjkbtepn8bqeb[24];
extern const uint8_t gm_sjkh8tfs2ljr9[33];
extern const uint8_t gm_sjpml17j24nb4[64];
extern const uint8_t gm_sjrtlfuv3os00[75];
extern const uint8_t gm_sjshc9nnj97ck[14];
extern const uint8_t gm_sjsv6e8j9nikr[7];
extern const uint8_t gm_sjvb17co9jlff[15];
extern const uint8_t gm_sk5vbnunk2sec[16];
extern const uint8_t gm_sk754mj3p1el6[2];
extern const uint8_t gm_sk7bri4eh56ps[17];
extern const uint8_t gm_sk83con0mdsfe[6];
extern const uint8_t gm_sk8hc0njn930q[43];
extern const uint8_t gm_sk9at358cmauo[27];
extern const uint8_t gm_ska00mcp5pgpq[53];
extern const uint8_t gm_skb7ep63k2hrh[10];
extern const uint8_t gm_skdo4nclevs6f[50];
extern const uint8_t gm_skfks8nrdfdgv[5];
extern const uint8_t gm_skfo9c0nr3nrd[50];
extern const uint8_t gm_skjfb4faajq73[13];
extern const uint8_t gm_skken1r6kdtb7[15];
extern const uint8_t gm_skkog7g7r3edb[8];
extern const uint8_t gm_skm9gd7ffroa4[7];
extern const uint8_t gm_skme3gpq5egsp[40];
extern const uint8_t gm_skr6p9lfc5ftp[11];
extern const uint8_t gm_sksgae11pvk6p[2];
extern const uint8_t gm_skt7g4v99o4j0[42];
extern const uint8_t gm_skuscavdu74bi[28];
extern const uint8_t gm_skusvrbuvvp37[13];
extern const uint8_t gm_sl1f8ibfoc1i1[13];
extern const uint8_t gm_sl1kcdemlk6n0[10];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl4ll6nrpr5rj[33];
extern const uint8_t gm_sl628i1qguhss[13];
extern const uint8_t gm_sl6b5b3hf34sr[9];
extern const uint8_t gm_sl6nsu82ds641[44];
extern const uint8_t gm_sl7pe4skltkbu[9];
extern const uint8_t gm_sl80cge5ts0aj[14];
extern const uint8_t gm_sl815v6oegv7n[14];
extern const uint8_t gm_sl935l3jslu0o[28];
extern const uint8_t gm_slc3rjglch387[50];
extern const uint8_t gm_slcena1cf99lj[24];
extern const uint8_t gm_sle8ns3533bst[16];
extern const uint8_t gm_slfddg7c1u1oc[62];
extern const uint8_t gm_slfinpjh0406b[47];
extern const uint8_t gm_slg6o1a142s3f[44];
extern const uint8_t gm_slgiebdce3332[8];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_slgu49nv3o8e7[12];
extern const uint8_t gm_sli291jkgotin[31];
extern const uint8_t gm_sljdair45oqft[31];
extern const uint8_t gm_slm25hfg2udo4[8];
extern const uint8_t gm_slmeqnp27emg7[9];
extern const uint8_t gm_slmnp81e6ev88[10];
extern const uint8_t gm_sln5qir3tgi7j[10];
extern const uint8_t gm_slnqcu8l15gll[12];
extern const uint8_t gm_slogf609ci4ki[19];
extern const uint8_t gm_slpi6dabivg2e[29];
extern const uint8_t gm_slpjnnki5g0r0[25];
extern const uint8_t gm_slu92ianijdhp[7];
extern const uint8_t gm_sluvntf7gk99f[3];
extern const uint8_t gm_sm0f8bs4gd2ma[18];
extern const uint8_t gm_sm34bm8ke9n7b[22];
extern const uint8_t gm_sm5ffrmin8340[10];
extern const uint8_t gm_sm732n1u78vvc[16];
extern const uint8_t gm_sm7cboss659pv[51];
extern const uint8_t gm_sm922ui8k0oca[9];
extern const uint8_t gm_sma4mtg5oj0hu[6];
extern const uint8_t gm_smaq5hrff6a5d[56];
extern const uint8_t gm_smbfsgie9fgg4[4];
extern const uint8_t gm_smhve5pq35drr[9];
extern const uint8_t gm_smi31ifpstnmf[9];
extern const uint8_t gm_smiaoqkobhu81[54];
extern const uint8_t gm_smlcnjfj6t3mc[6];
extern const uint8_t gm_smnkiec8dekcp[8];
extern const uint8_t gm_smoi1nh7b1b6o[65];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smp6ue9h98hbc[31];
extern const uint8_t gm_smpb9qb8m3meo[7];
extern const uint8_t gm_smrc1u3r4i5hd[7];
extern const uint8_t gm_smsmo0f5ao530[10];
extern const uint8_t gm_smu66euo8vd0i[78];
extern const uint8_t gm_smuct353cc4hq[5];
extern const uint8_t gm_smveofvji3v9j[27];
extern const uint8_t gm_sn0ug6ammghf0[8];
extern const uint8_t gm_sn1seggk13bop[4];
extern const uint8_t gm_sn2e6t65fstoj[19];
extern const uint8_t gm_sn8c3ncqbb12q[8];
extern const uint8_t gm_sn8d077r4fgpq[26];
extern const uint8_t gm_sn9ukk6hbsimm[3];
extern const uint8_t gm_snaq7hvenqsum[4];
extern const uint8_t gm_snb1pvju20aqn[7];
extern const uint8_t gm_snbque26o7lbi[7];
extern const uint8_t gm_snenkhfev166s[3];
extern const uint8_t gm_snf877edekrff[11];
extern const uint8_t gm_snf9ak4s55usv[18];
extern const uint8_t gm_snfsrvfr6vnkt[8];
extern const uint8_t gm_sngckqdbegtlc[26];
extern const uint8_t gm_snh0sl2cdagdn[13];
extern const uint8_t gm_snhamhc7ig6ce[25];
extern const uint8_t gm_snhkhrbd8tjtf[45];
extern const uint8_t gm_snhrhna1656s7[10];
extern const uint8_t gm_snja4gioias3h[19];
extern const uint8_t gm_snkldl7hr4htt[4];
extern const uint8_t gm_snku1611u1u7p[9];
extern const uint8_t gm_snm19vfbec4q3[19];
extern const uint8_t gm_snmrruc88a739[10];
extern const uint8_t gm_snpp5o7gj4ij7[10];
extern const uint8_t gm_snqbh8eqcn135[17];
extern const uint8_t gm_snqnbq4qjgiud[10];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_snrk30ug2qmu2[8];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_snsqui8o89u28[15];
extern const uint8_t gm_snstimc3n04u0[12];
extern const uint8_t gm_snuadcbi5e786[15];
extern const uint8_t gm_snukl6jqep6jf[4];
extern const uint8_t gm_snvodad5t43r7[11];
extern const uint8_t gm_so1m4qmhi2fvm[93];
extern const uint8_t gm_so3bl4q7kp6gl[21];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so8g4o8hee3cb[7];
extern const uint8_t gm_so91sclkgrupd[33];
extern const uint8_t gm_so94vinsu4uib[50];
extern const uint8_t gm_so974fc87d9or[10];
extern const uint8_t gm_so9fi6r28770a[3];
extern const uint8_t gm_sob1n7uh7kpps[14];
extern const uint8_t gm_sobs7l750ifvi[21];
extern const uint8_t gm_sodg3e7aummvt[8];
extern const uint8_t gm_soeo46rfuspd5[32];
extern const uint8_t gm_soi6iv1hnej40[13];
extern const uint8_t gm_soimgd0jo62fr[28];
extern const uint8_t gm_solguqm0afvc4[44];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_sonj11h81op8f[70];
extern const uint8_t gm_sor8flejv9lfq[67];
extern const uint8_t gm_souep3pirutur[55];
extern const uint8_t gm_sovlckpk2gctr[16];
extern const uint8_t gm_sovuv2u21g5ui[53];
extern const uint8_t gm_sp1784q48t8s2[4];
extern const uint8_t gm_sp2a19d61vbe0[4];
extern const uint8_t gm_sp4skfj2bn2ut[7];
extern const uint8_t gm_sp4uhnkunj2cg[3];
extern const uint8_t gm_sp8h6qkr4b6hg[12];
extern const uint8_t gm_sp8o48ld4n4jq[24];
extern const uint8_t gm_spbv5h8c0ukao[5];
extern const uint8_t gm_spdkbvjffkg4b[11];
extern const uint8_t gm_speqccsekfe3i[19];
extern const uint8_t gm_spffvcegd6os6[6];
extern const uint8_t gm_spfleivdeduud[4];
extern const uint8_t gm_spit8mdn0781q[26];
extern const uint8_t gm_spm4139orpkvm[10];
extern const uint8_t gm_spni6j7splqto[8];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_spot2fttpejmn[17];
extern const uint8_t gm_sppcsr92ukfol[64];
extern const uint8_t gm_sppdecfevt4e8[144];
extern const uint8_t gm_sppeomacjvkpm[7];
extern const uint8_t gm_spqlqjii789ln[57];
extern const uint8_t gm_sprj2pveuq1p8[13];
extern const uint8_t gm_spsbmlrti644m[11];
extern const uint8_t gm_sptnm8c6c52dr[7];
extern const uint8_t gm_spts1f8sg22km[18];
extern const uint8_t gm_sq05ai6ts8qlk[17];
extern const uint8_t gm_sq0s9qq0r5kj5[14];
extern const uint8_t gm_sq0vrp87uto2u[12];
extern const uint8_t gm_sq1mn6f7h111r[3];
extern const uint8_t gm_sq2e6tj3vu7de[10];
extern const uint8_t gm_sq3r7vbcbs4ll[26];
extern const uint8_t gm_sq44pip3d42v7[43];
extern const uint8_t gm_sq4jcg2uujqmj[16];
extern const uint8_t gm_sq7c24l9r5rti[118];
extern const uint8_t gm_sq7k2sk4t9rbi[11];
extern const uint8_t gm_sq7ohh8h77bn7[26];
extern const uint8_t gm_sq7tob97ji30g[590];
extern const uint8_t gm_sq89uknu8mulu[8];
extern const uint8_t gm_sq95m8isfa7vd[2];
extern const uint8_t gm_sq9jk07jm2tgi[10];
extern const uint8_t gm_sq9org4qoda29[12];
extern const uint8_t gm_sqfu5kl4vat80[9];
extern const uint8_t gm_sqhtkmjf7oi52[24];
extern const uint8_t gm_sqin9fcebg38h[7];
extern const uint8_t gm_sqj30sl6emk0g[49];
extern const uint8_t gm_sqkcsn1qihjbl[41];
extern const uint8_t gm_sqn4031c223rk[13];
extern const uint8_t gm_sqp133sovb148[25];
extern const uint8_t gm_sqsb0jek355o9[17];
extern const uint8_t gm_sqsif66ul02r3[49];
extern const uint8_t gm_squr90ahaf9ht[13];
extern const uint8_t gm_sqvb27hiolbh8[11];
extern const uint8_t gm_sqvepl1893o5g[3];
extern const uint8_t gm_sqviis18fpvj7[5];
extern const uint8_t gm_sr0ifp0tsc2o8[82];
extern const uint8_t gm_sr0lbho386s8m[16];
extern const uint8_t gm_sr1771cdvnoir[23];
extern const uint8_t gm_sr1lb1m0kmmrh[46];
extern const uint8_t gm_sr244s00qj01d[3];
extern const uint8_t gm_sr249jcbafdbm[8];
extern const uint8_t gm_sr2kfei26cj64[18];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr6b2mblh2jam[223];
extern const char gm_src0s0aq2lhn254[];
extern const char gm_src2n2ugogq2cq2[];
extern const char gm_src361hl447ggcv[];
extern const char gm_src3a4t4bi1ba85[];
extern const char gm_src3s76fqo1a9jk[];
extern const char gm_src41vqrhgekac9[];
extern const char gm_src69n5c58f170g[];
extern const char gm_srcbq9k9kvdokbf[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcfsgd7am8l08o[];
extern const char gm_srcgfglnv8p059r[];
extern const char gm_srcht195tfrfuqo[];
extern const char gm_srci09ctgf0djoe[];
extern const char gm_srciagdq75um1d5[];
extern const char gm_srcib2fud1eu3hn[];
extern const char gm_srcjc9t03tu0avh[];
extern const char gm_srckqq23s76kk95[];
extern const char gm_srcl43af23eher3[];
extern const char gm_srcn6q5fuum979p[];
extern const char gm_srco9vbah234t6e[];
extern const char gm_srcqp133sovb148[];
extern const char gm_srcrorgjlg51brd[];
extern const char gm_srcu88u81mgf56v[];
extern const char gm_srcush70170kjg3[];
extern const char gm_srcuvj7t66sp6i8[];
extern const uint8_t gm_srd5daqbo6ilc[58];
extern const uint8_t gm_sre51cnt7pim3[35];
extern const uint8_t gm_srehvgd1sod2m[18];
extern const uint8_t gm_srf9bvvbf4gso[5];
extern const uint8_t gm_srfobl8913gvl[3];
extern const uint8_t gm_srgstc3785gqh[21];
extern const uint8_t gm_srhtnnu7r6ead[20];
extern const uint8_t gm_sri78umnjbra8[11];
extern const uint8_t gm_srjb0lv60gms5[62];
extern const uint8_t gm_srjkl5qvdutgq[5];
extern const uint8_t gm_srkbv7g2spehb[33];
extern const uint8_t gm_srkol0piugptj[14];
extern const uint8_t gm_srok3f5iht8q8[23];
extern const uint8_t gm_srqehfttj6ngk[4];
extern const uint8_t gm_srsqg3jktvvh1[34];
extern const uint8_t gm_sruk98mc5gf6c[44];
extern const uint8_t gm_srv4cua6q51nq[5];
extern const uint8_t gm_srv4dcfccuset[3];
extern const uint8_t gm_ss3kdmf5g7qmv[82];
extern const uint8_t gm_ss558hlhv1kah[31];
extern const uint8_t gm_ss64a6836b0dg[16];
extern const uint8_t gm_ss67f0gmfen1m[3];
extern const uint8_t gm_ss7o0fh7vmtvb[20];
extern const uint8_t gm_ss8vfi8kj31rc[6];
extern const uint8_t gm_ss9d6rvgfqq53[13];
extern const uint8_t gm_ss9rpos7stctm[34];
extern const uint8_t gm_ssb6m4k22290v[17];
extern const uint8_t gm_sscmtmpbttmhb[93];
extern const uint8_t gm_sseb1k7dlt7ge[67];
extern const uint8_t gm_ssffver18si54[25];
extern const uint8_t gm_ssift49n290vj[5];
extern const uint8_t gm_ssj9ulrs1osk7[9];
extern const uint8_t gm_ssmuvuejgvj6b[27];
extern const uint8_t gm_ssnbkpbck3vbo[22];
extern const uint8_t gm_ssp208k4afn15[23];
extern const uint8_t gm_ssqifgr2icd6s[3];
extern const uint8_t gm_ssr6vk8erbj18[13];
extern const uint8_t gm_ssud7c614kqjt[5];
extern const uint8_t gm_ssv5povjldd7c[3];
extern const uint8_t gm_ssvhg9e7o4lcq[32];
extern const uint8_t gm_st2nn5u1qsdr0[9];
extern const uint8_t gm_st35tcurhvabs[31];
extern const uint8_t gm_st372o27heg6u[57];
extern const uint8_t gm_st3rinvb6uq73[35];
extern const uint8_t gm_st4c97p4hek1p[27];
extern const uint8_t gm_st4gqcsm35nph[90];
extern const uint8_t gm_st52k2850n5r5[5];
extern const uint8_t gm_st5ngsmk07040[8];
extern const uint8_t gm_st863l6q1ue0t[22];
extern const uint8_t gm_st87fk7ojs4l8[6];
extern const uint8_t gm_st8h6qvqu7ddb[30];
extern const uint8_t gm_stbno5snno6c5[8];
extern const uint8_t gm_stbrououb87po[51];
extern const uint8_t gm_stc3e0j0moc2h[5];
extern const uint8_t gm_ste2c9ch6037f[10];
extern const uint8_t gm_stfd80s46313k[38];
extern const uint8_t gm_stfm95vqmnfl4[14];
extern const uint8_t gm_stgra1esdnhlk[12];
extern const uint8_t gm_stjq3hbrk4g4r[4];
extern const uint8_t gm_stk9qd6rl9jdj[21];
extern const uint8_t gm_stkm2m8f3okk8[18];
extern const uint8_t gm_stl4dqpj6esk9[14];
extern const uint8_t gm_stlamkovo4l42[4];
extern const uint8_t gm_stmau395n74vu[86];
extern const uint8_t gm_stnv0suiruu5q[11];
extern const uint8_t gm_stocunr1upos5[9];
extern const uint8_t gm_stodagslb5k5b[7];
extern const uint8_t gm_str25ikmmf65s[22];
extern const uint8_t gm_sts2e9lggtpr2[47];
extern const uint8_t gm_stt50isac07pf[46];
extern const uint8_t gm_stucn95m8hs6h[9];
extern const uint8_t gm_su0gvqh5vvvlj[37];
extern const uint8_t gm_su0l53i30raa8[6];
extern const uint8_t gm_su28d8kir9fan[10];
extern const uint8_t gm_su4j8ek23cevi[51];
extern const uint8_t gm_su6ipjjrnjs7p[10];
extern const uint8_t gm_su6oav9vpqcnu[17];
extern const uint8_t gm_su71itml70ikf[5];
extern const uint8_t gm_suafpipqeom8q[7];
extern const uint8_t gm_sub4382v1jjgm[9];
extern const uint8_t gm_suc2pvoh9ktdi[6];
extern const uint8_t gm_sue4ionbe9lgh[21];
extern const uint8_t gm_sueo2nge7h013[14];
extern const uint8_t gm_suevj69t71tjc[35];
extern const uint8_t gm_sufoqrq4onvgh[16];
extern const uint8_t gm_suhl0206dfbdm[5];
extern const uint8_t gm_suiab49hlgv7g[25];
extern const uint8_t gm_suiq4ou0s86ho[14];
extern const uint8_t gm_suod5ocif7o5v[5];
extern const uint8_t gm_suqchf5vh2hqp[5];
extern const uint8_t gm_sv0fbf330lmcd[8];
extern const uint8_t gm_sv1f0l9ks3lvu[25];
extern const uint8_t gm_sv6aum92v93la[4];
extern const uint8_t gm_sv732pptj1lih[10];
extern const uint8_t gm_sv9jevi79t2fp[46];
extern const uint8_t gm_sva00705rulm9[41];
extern const uint8_t gm_svbrm62b64ga9[11];
extern const uint8_t gm_svc1hcla4tqfb[6];
extern const uint8_t gm_svdi2pk0uienp[45];
extern const uint8_t gm_sveol5dvm5sd7[20];
extern const uint8_t gm_svfnjied40n2u[13];
extern const uint8_t gm_svgaurqm99100[48];
extern const uint8_t gm_sviu03g0f5s30[43];
extern const uint8_t gm_svjpbs3o1on3v[183];
extern const uint8_t gm_svk3u470blc4u[9];
extern const uint8_t gm_svksed7nkdegg[25];
extern const uint8_t gm_svn94halp7d1n[22];
extern const uint8_t gm_svo0v47tsnb8b[14];
extern const uint8_t gm_svpdinmqvv7hk[12];
extern const uint8_t gm_svstbjrqdnepr[18];
extern const uint8_t gm_svth7kg659g2i[13];
extern const uint8_t gm_svtkcim3vundp[18];
extern const uint8_t gm_svuqipdfg8jie[43];
extern const uint8_t gm_svv63hse0pejb[18];
extern const gm_tmpl_piece gm_tpl01fkj9ukhaa3_p[];
extern const gm_spec *const gm_tpl02lckpq8ae01_s[];
extern const gm_spec *const gm_tpl04hr2npsr626_s[];
extern const gm_spec *const gm_tpl06vq09a1bq44_s[];
extern const gm_tmpl_piece gm_tpl07e4gjk0ub6d_p[];
extern const gm_tmpl_piece gm_tpl09kglfpefe8i_p[];
extern const gm_tmpl gm_tpl09r2acmjpthi;
extern const uint32_t gm_tpl09r2acmjpthi_i[];
extern const gm_tmpl_piece gm_tpl09r2acmjpthi_p[];
extern const gm_spec *const gm_tpl09r2acmjpthi_s[];
extern const gm_spec *const gm_tpl0c6dqa77t4d7_s[];
extern const gm_tmpl gm_tpl0djpliea0o38;
extern const uint32_t gm_tpl0djpliea0o38_i[];
extern const gm_tmpl_piece gm_tpl0djpliea0o38_p[];
extern const gm_spec *const gm_tpl0djpliea0o38_s[];
extern const uint32_t gm_tpl0e4rd6ag9tqa_i[];
extern const uint32_t gm_tpl0elencma14kh_i[];
extern const gm_spec *const gm_tpl0eln6evo1vf9_s[];
extern const gm_spec *const gm_tpl0jqr8rur2t1a_s[];
extern const gm_spec *const gm_tpl0lggla435q5r_s[];
extern const uint32_t gm_tpl0p9msdiklpek_i[];
extern const uint32_t gm_tpl0scna75sco5f_i[];
extern const uint32_t gm_tpl0stjtt2gdn50_i[];
extern const gm_spec *const gm_tpl0uott3s3afvp_s[];
extern const gm_tmpl_piece gm_tpl1063t2ivhtlr_p[];
extern const uint32_t gm_tpl10tenob4hk5k_i[];
extern const gm_tmpl_piece gm_tpl10tenob4hk5k_p[];
extern const uint32_t gm_tpl128vde47jcsu_i[];
extern const gm_tmpl gm_tpl12e8u6hvkejb;
extern const uint32_t gm_tpl12e8u6hvkejb_i[];
extern const gm_tmpl_piece gm_tpl12e8u6hvkejb_p[];
extern const gm_spec *const gm_tpl12e8u6hvkejb_s[];
extern const gm_tmpl gm_tpl13c887f2o944;
extern const uint32_t gm_tpl13c887f2o944_i[];
extern const gm_tmpl_piece gm_tpl13c887f2o944_p[];
extern const gm_spec *const gm_tpl13c887f2o944_s[];
extern const gm_tmpl gm_tpl149k5asebpko;
extern const uint32_t gm_tpl149k5asebpko_i[];
extern const gm_tmpl_piece gm_tpl149k5asebpko_p[];
extern const gm_spec *const gm_tpl149k5asebpko_s[];
extern const gm_spec *const gm_tpl14n6ndgi62j1_s[];
extern const gm_spec *const gm_tpl150n44984e0j_s[];
extern const gm_tmpl_piece gm_tpl16gsv91msflc_p[];
extern const gm_tmpl gm_tpl17l9mok2be4a;
extern const uint32_t gm_tpl17l9mok2be4a_i[];
extern const gm_tmpl_piece gm_tpl17l9mok2be4a_p[];
extern const gm_spec *const gm_tpl17l9mok2be4a_s[];
extern const gm_tmpl gm_tpl18roma1gvhpk;
extern const uint32_t gm_tpl18roma1gvhpk_i[];
extern const gm_tmpl_piece gm_tpl18roma1gvhpk_p[];
extern const gm_spec *const gm_tpl18roma1gvhpk_s[];
extern const gm_tmpl_piece gm_tpl1a3usdkusvtq_p[];
extern const uint32_t gm_tpl1blafg62e77e_i[];
extern const gm_spec *const gm_tpl1f5t4gadpj5n_s[];
extern const gm_tmpl gm_tpl1f7c1o805fpf;
extern const uint32_t gm_tpl1f7c1o805fpf_i[];
extern const gm_tmpl_piece gm_tpl1f7c1o805fpf_p[];
extern const gm_spec *const gm_tpl1f7c1o805fpf_s[];
extern const uint32_t gm_tpl1hek9uhvdtmo_i[];
extern const gm_tmpl gm_tpl1in0d1s2ofai;
extern const uint32_t gm_tpl1in0d1s2ofai_i[];
extern const gm_tmpl_piece gm_tpl1in0d1s2ofai_p[];
extern const gm_spec *const gm_tpl1in0d1s2ofai_s[];
extern const gm_spec *const gm_tpl1jgrbdjt2sm3_s[];
extern const uint32_t gm_tpl1nqa0en23gvp_i[];
extern const gm_tmpl gm_tpl1nu6rmh8q2pa;
extern const uint32_t gm_tpl1nu6rmh8q2pa_i[];
extern const gm_tmpl_piece gm_tpl1nu6rmh8q2pa_p[];
extern const gm_spec *const gm_tpl1nu6rmh8q2pa_s[];
extern const gm_tmpl_piece gm_tpl1q6o13b940dg_p[];
extern const gm_tmpl gm_tpl1sdu3l536hkg;
extern const uint32_t gm_tpl1sdu3l536hkg_i[];
extern const gm_tmpl_piece gm_tpl1sdu3l536hkg_p[];
extern const gm_spec *const gm_tpl1sdu3l536hkg_s[];
extern const gm_tmpl gm_tpl21lvst2ss96k;
extern const uint32_t gm_tpl21lvst2ss96k_i[];
extern const gm_tmpl_piece gm_tpl21lvst2ss96k_p[];
extern const gm_spec *const gm_tpl21lvst2ss96k_s[];
extern const gm_tmpl_piece gm_tpl25kthbf516e6_p[];
extern const gm_tmpl gm_tpl29pahnav2feq;
extern const uint32_t gm_tpl29pahnav2feq_i[];
extern const gm_tmpl_piece gm_tpl29pahnav2feq_p[];
extern const gm_spec *const gm_tpl29pahnav2feq_s[];
extern const uint32_t gm_tpl2a8tmpvk11vt_i[];
extern const gm_spec *const gm_tpl2d8hdhnr24pd_s[];
extern const gm_spec *const gm_tpl2jsq89buriv9_s[];
extern const gm_spec *const gm_tpl2lqr5lnbpsvm_s[];
extern const uint32_t gm_tpl2n21e2pibb33_i[];
extern const uint32_t gm_tpl2od99j0nh2ah_i[];
extern const gm_spec *const gm_tpl2od99j0nh2ah_s[];
extern const gm_tmpl gm_tpl2qrjfa8j0fl5;
extern const uint32_t gm_tpl2qrjfa8j0fl5_i[];
extern const gm_tmpl_piece gm_tpl2qrjfa8j0fl5_p[];
extern const gm_spec *const gm_tpl2qrjfa8j0fl5_s[];
extern const gm_tmpl_piece gm_tpl2r84u6vnc58k_p[];
extern const gm_spec *const gm_tpl2r84u6vnc58k_s[];
extern const gm_tmpl_piece gm_tpl2uf0gbqi8flv_p[];
extern const gm_spec *const gm_tpl30bsqpfobjg8_s[];
extern const gm_tmpl gm_tpl32a3esdpchum;
extern const uint32_t gm_tpl32a3esdpchum_i[];
extern const gm_tmpl_piece gm_tpl32a3esdpchum_p[];
extern const gm_spec *const gm_tpl32a3esdpchum_s[];
extern const uint32_t gm_tpl32o7ct8vibbi_i[];
extern const gm_tmpl_piece gm_tpl33em4maossan_p[];
extern const uint32_t gm_tpl34tavcs9635o_i[];
extern const gm_tmpl_piece gm_tpl34tavcs9635o_p[];
extern const gm_tmpl_piece gm_tpl386j11hdkrib_p[];
extern const gm_tmpl gm_tpl3bnq2anocte9;
extern const uint32_t gm_tpl3bnq2anocte9_i[];
extern const gm_tmpl_piece gm_tpl3bnq2anocte9_p[];
extern const gm_spec *const gm_tpl3bnq2anocte9_s[];
extern const uint32_t gm_tpl3cldid2v21cr_i[];
extern const gm_tmpl gm_tpl3crcnfsq9afg;
extern const uint32_t gm_tpl3crcnfsq9afg_i[];
extern const gm_tmpl_piece gm_tpl3crcnfsq9afg_p[];
extern const gm_spec *const gm_tpl3crcnfsq9afg_s[];
extern const gm_spec *const gm_tpl3dghmndqn708_s[];
extern const uint32_t gm_tpl3jlrgt0cfgj3_i[];
extern const gm_tmpl gm_tpl3melp777ubs8;
extern const uint32_t gm_tpl3melp777ubs8_i[];
extern const gm_tmpl_piece gm_tpl3melp777ubs8_p[];
extern const gm_spec *const gm_tpl3melp777ubs8_s[];
extern const gm_tmpl_piece gm_tpl3pvc6fn0aqps_p[];
extern const uint32_t gm_tpl3qt6ss8l9cgf_i[];
extern const gm_tmpl_piece gm_tpl43224j8old0s_p[];
extern const gm_spec *const gm_tpl43ga74tkr85q_s[];
extern const gm_tmpl_piece gm_tpl461nvut9qmgp_p[];
extern const uint32_t gm_tpl46u099ch4aa2_i[];
extern const gm_tmpl_piece gm_tpl46u099ch4aa2_p[];
extern const gm_tmpl_piece gm_tpl48l20a2sm5r0_p[];
extern const gm_tmpl_piece gm_tpl499l2fj2qs8e_p[];
extern const gm_spec *const gm_tpl499l2fj2qs8e_s[];
extern const gm_tmpl gm_tpl4aenjc55fjmk;
extern const uint32_t gm_tpl4aenjc55fjmk_i[];
extern const gm_tmpl_piece gm_tpl4aenjc55fjmk_p[];
extern const gm_spec *const gm_tpl4aenjc55fjmk_s[];
extern const gm_spec *const gm_tpl4agmckd5aebn_s[];
extern const gm_tmpl gm_tpl4bj6lgqq92ev;
extern const uint32_t gm_tpl4bj6lgqq92ev_i[];
extern const gm_tmpl_piece gm_tpl4bj6lgqq92ev_p[];
extern const gm_spec *const gm_tpl4bj6lgqq92ev_s[];
extern const gm_tmpl_piece gm_tpl4clb07vpsm45_p[];
extern const gm_tmpl gm_tpl4esqdh06rpvt;
extern const uint32_t gm_tpl4esqdh06rpvt_i[];
extern const gm_tmpl_piece gm_tpl4esqdh06rpvt_p[];
extern const gm_spec *const gm_tpl4esqdh06rpvt_s[];
extern const uint32_t gm_tpl4fsqp48pmnd1_i[];
extern const gm_tmpl_piece gm_tpl4ht4dp62es1n_p[];
extern const gm_tmpl_piece gm_tpl4iu2nfn1okgb_p[];
extern const uint32_t gm_tpl4j60geuv9mvj_i[];
extern const gm_spec *const gm_tpl4lt7abhi3ej4_s[];
extern const uint32_t gm_tpl4sdckuvlf4dl_i[];
extern const gm_tmpl_piece gm_tpl4v50lsgojquh_p[];
extern const uint32_t gm_tpl500h9j75csqa_i[];
extern const gm_spec *const gm_tpl5536lp5da6eq_s[];
extern const gm_spec *const gm_tpl56vmcuv96cg9_s[];
extern const gm_tmpl gm_tpl570sljg0ivt5;
extern const uint32_t gm_tpl570sljg0ivt5_i[];
extern const gm_tmpl_piece gm_tpl570sljg0ivt5_p[];
extern const gm_spec *const gm_tpl570sljg0ivt5_s[];
extern const gm_tmpl gm_tpl58k6ai39p40h;
extern const uint32_t gm_tpl58k6ai39p40h_i[];
extern const gm_tmpl_piece gm_tpl58k6ai39p40h_p[];
extern const gm_spec *const gm_tpl58k6ai39p40h_s[];
extern const gm_tmpl_piece gm_tpl5a2cf520ffq7_p[];
extern const gm_spec *const gm_tpl5fhcgp5i42cd_s[];
extern const gm_tmpl gm_tpl5g8f9c4f30p4;
extern const uint32_t gm_tpl5g8f9c4f30p4_i[];
extern const gm_tmpl_piece gm_tpl5g8f9c4f30p4_p[];
extern const gm_spec *const gm_tpl5g8f9c4f30p4_s[];
extern const gm_tmpl gm_tpl5gt902348obb;
extern const uint32_t gm_tpl5gt902348obb_i[];
extern const gm_tmpl_piece gm_tpl5gt902348obb_p[];
extern const gm_spec *const gm_tpl5gt902348obb_s[];
extern const gm_tmpl_piece gm_tpl5ib07ttm8l1f_p[];
extern const uint32_t gm_tpl5j4ccpkfjf0e_i[];
extern const uint32_t gm_tpl5jb9rn2u95g6_i[];
extern const uint32_t gm_tpl5jffirbo3a3v_i[];
extern const gm_tmpl gm_tpl5k9cbtln6m3f;
extern const uint32_t gm_tpl5k9cbtln6m3f_i[];
extern const gm_tmpl_piece gm_tpl5k9cbtln6m3f_p[];
extern const gm_spec *const gm_tpl5k9cbtln6m3f_s[];
extern const gm_tmpl gm_tpl5m0ku1mi16i0;
extern const uint32_t gm_tpl5m0ku1mi16i0_i[];
extern const gm_tmpl_piece gm_tpl5m0ku1mi16i0_p[];
extern const gm_spec *const gm_tpl5m0ku1mi16i0_s[];
extern const gm_tmpl gm_tpl5ncc9ksm4v9s;
extern const uint32_t gm_tpl5ncc9ksm4v9s_i[];
extern const gm_tmpl_piece gm_tpl5ncc9ksm4v9s_p[];
extern const gm_spec *const gm_tpl5ncc9ksm4v9s_s[];
extern const gm_spec *const gm_tpl5prdhjdrg194_s[];
extern const gm_tmpl gm_tpl5sv1c5aseav3;
extern const uint32_t gm_tpl5sv1c5aseav3_i[];
extern const gm_tmpl_piece gm_tpl5sv1c5aseav3_p[];
extern const gm_spec *const gm_tpl5sv1c5aseav3_s[];
extern const gm_tmpl gm_tpl5svfna5ij5ui;
extern const uint32_t gm_tpl5svfna5ij5ui_i[];
extern const gm_tmpl_piece gm_tpl5svfna5ij5ui_p[];
extern const gm_spec *const gm_tpl5svfna5ij5ui_s[];
extern const gm_spec *const gm_tpl5t4mm96lhl1f_s[];
extern const gm_spec *const gm_tpl5uqj3jbiq5f0_s[];
extern const uint32_t gm_tpl5vbp9fc0mpc1_i[];
extern const gm_spec *const gm_tpl6104ee3qfshr_s[];
extern const uint32_t gm_tpl6186pbdul6ge_i[];
extern const gm_spec *const gm_tpl63iuq3je4sbr_s[];
extern const gm_tmpl_piece gm_tpl64ltc7suc5qg_p[];
extern const gm_spec *const gm_tpl65nnuqtjd24o_s[];
extern const gm_tmpl gm_tpl6bbk9j7tkvf7;
extern const uint32_t gm_tpl6bbk9j7tkvf7_i[];
extern const gm_tmpl_piece gm_tpl6bbk9j7tkvf7_p[];
extern const gm_spec *const gm_tpl6bbk9j7tkvf7_s[];
extern const gm_tmpl gm_tpl6bjoajp2fh2n;
extern const uint32_t gm_tpl6bjoajp2fh2n_i[];
extern const gm_tmpl_piece gm_tpl6bjoajp2fh2n_p[];
extern const gm_spec *const gm_tpl6bjoajp2fh2n_s[];
extern const gm_tmpl gm_tpl6boglt2rkmh4;
extern const uint32_t gm_tpl6boglt2rkmh4_i[];
extern const gm_tmpl_piece gm_tpl6boglt2rkmh4_p[];
extern const gm_spec *const gm_tpl6boglt2rkmh4_s[];
extern const gm_tmpl gm_tpl6cs6ch4uvrua;
extern const uint32_t gm_tpl6cs6ch4uvrua_i[];
extern const gm_tmpl_piece gm_tpl6cs6ch4uvrua_p[];
extern const gm_spec *const gm_tpl6cs6ch4uvrua_s[];
extern const gm_spec *const gm_tpl6getk9kgh5bo_s[];
extern const gm_tmpl_piece gm_tpl6gp425a13qgr_p[];
extern const uint32_t gm_tpl6ih523lg42o0_i[];
extern const gm_tmpl gm_tpl6jo4mmkdq2l1;
extern const uint32_t gm_tpl6jo4mmkdq2l1_i[];
extern const gm_tmpl_piece gm_tpl6jo4mmkdq2l1_p[];
extern const gm_spec *const gm_tpl6jo4mmkdq2l1_s[];
extern const gm_tmpl_piece gm_tpl6jvp14b95poe_p[];
extern const gm_tmpl gm_tpl6lglgm4h86cm;
extern const uint32_t gm_tpl6lglgm4h86cm_i[];
extern const gm_tmpl_piece gm_tpl6lglgm4h86cm_p[];
extern const gm_spec *const gm_tpl6lglgm4h86cm_s[];
extern const gm_tmpl gm_tpl6qj65gvm8vp3;
extern const uint32_t gm_tpl6qj65gvm8vp3_i[];
extern const gm_tmpl_piece gm_tpl6qj65gvm8vp3_p[];
extern const gm_spec *const gm_tpl6qj65gvm8vp3_s[];
extern const gm_tmpl gm_tpl6r9reg6pnruq;
extern const uint32_t gm_tpl6r9reg6pnruq_i[];
extern const gm_tmpl_piece gm_tpl6r9reg6pnruq_p[];
extern const gm_spec *const gm_tpl6r9reg6pnruq_s[];
extern const gm_tmpl_piece gm_tpl6salfcvi63n2_p[];
extern const gm_spec *const gm_tpl6ue06erksjt1_s[];
extern const gm_tmpl_piece gm_tpl725frec6ncea_p[];
extern const uint32_t gm_tpl72mtfkpkabvi_i[];
extern const gm_tmpl_piece gm_tpl737bm31hf71o_p[];
extern const gm_tmpl gm_tpl74mr52kbqst5;
extern const uint32_t gm_tpl74mr52kbqst5_i[];
extern const gm_tmpl_piece gm_tpl74mr52kbqst5_p[];
extern const gm_spec *const gm_tpl74mr52kbqst5_s[];
extern const gm_tmpl_piece gm_tpl74rusad95v1v_p[];
extern const gm_tmpl gm_tpl77gpruiccsl2;
extern const uint32_t gm_tpl77gpruiccsl2_i[];
extern const gm_tmpl_piece gm_tpl77gpruiccsl2_p[];
extern const gm_spec *const gm_tpl77gpruiccsl2_s[];
extern const uint32_t gm_tpl77hog51tnj6o_i[];
extern const gm_tmpl gm_tpl7aoj9fb7u714;
extern const uint32_t gm_tpl7aoj9fb7u714_i[];
extern const gm_tmpl_piece gm_tpl7aoj9fb7u714_p[];
extern const gm_spec *const gm_tpl7aoj9fb7u714_s[];
extern const gm_tmpl_piece gm_tpl7bbfeces83t7_p[];
extern const gm_tmpl_piece gm_tpl7dh44jmr11le_p[];
extern const gm_spec *const gm_tpl7dh44jmr11le_s[];
extern const gm_spec *const gm_tpl7hvv6i3t3o0k_s[];
extern const gm_tmpl_piece gm_tpl7jm92eald8b2_p[];
extern const gm_tmpl_piece gm_tpl7kp6007qjdtb_p[];
extern const uint32_t gm_tpl7ll3166bkl17_i[];
extern const gm_tmpl gm_tpl7q3877j711qc;
extern const uint32_t gm_tpl7q3877j711qc_i[];
extern const gm_tmpl_piece gm_tpl7q3877j711qc_p[];
extern const gm_spec *const gm_tpl7q3877j711qc_s[];
extern const uint32_t gm_tpl7ufg84gs1lc7_i[];
extern const gm_tmpl_piece gm_tpl7ut0r685hcaa_p[];
extern const gm_tmpl_piece gm_tpl82jcbmk7trf0_p[];
extern const uint32_t gm_tpl82nt5tav1er7_i[];
extern const gm_spec *const gm_tpl83abvjjf3qd1_s[];
extern const gm_spec *const gm_tpl8lt5kipnmd64_s[];
extern const gm_spec *const gm_tpl8nmc259qeh4g_s[];
extern const gm_spec *const gm_tpl8ocve2bpsu72_s[];
extern const gm_tmpl_piece gm_tpl8qio6t1f01je_p[];
extern const uint32_t gm_tpl8qng452btr2a_i[];
extern const gm_tmpl gm_tpl8s8bnem30e1s;
extern const uint32_t gm_tpl8s8bnem30e1s_i[];
extern const gm_tmpl_piece gm_tpl8s8bnem30e1s_p[];
extern const gm_spec *const gm_tpl8s8bnem30e1s_s[];
extern const gm_spec *const gm_tpl8un84v07fkn8_s[];
extern const gm_spec *const gm_tpl8vbes2v6184u_s[];
extern const gm_tmpl_piece gm_tpl941gb7vu8kgv_p[];
extern const gm_tmpl gm_tpl955dep3t38r6;
extern const uint32_t gm_tpl955dep3t38r6_i[];
extern const gm_tmpl_piece gm_tpl955dep3t38r6_p[];
extern const gm_spec *const gm_tpl955dep3t38r6_s[];
extern const uint32_t gm_tpl9jrfnomsrfk1_i[];
extern const uint32_t gm_tpl9kqhb5r0uube_i[];
extern const gm_tmpl_piece gm_tpl9kqhb5r0uube_p[];
extern const uint32_t gm_tpl9kt3nn7p3a92_i[];
extern const gm_tmpl_piece gm_tpl9red218f96cc_p[];
extern const gm_tmpl gm_tpl9sifsarv7t06;
extern const uint32_t gm_tpl9sifsarv7t06_i[];
extern const gm_tmpl_piece gm_tpl9sifsarv7t06_p[];
extern const gm_spec *const gm_tpl9sifsarv7t06_s[];
extern const gm_tmpl_piece gm_tpl9v8qcr7jilen_p[];
extern const uint32_t gm_tpla67mmq1id2h3_i[];
extern const uint32_t gm_tpla6bh7vggjpkn_i[];
extern const gm_tmpl_piece gm_tpla6bh7vggjpkn_p[];
extern const gm_tmpl_piece gm_tpla6iguqiv4jat_p[];
extern const gm_tmpl gm_tpla843kfhqtvit;
extern const uint32_t gm_tpla843kfhqtvit_i[];
extern const gm_tmpl_piece gm_tpla843kfhqtvit_p[];
extern const gm_spec *const gm_tpla843kfhqtvit_s[];
extern const gm_spec *const gm_tpla93ou7df923g_s[];
extern const gm_spec *const gm_tplaahjt316h1v3_s[];
extern const gm_tmpl gm_tplablvqji1bpu7;
extern const uint32_t gm_tplablvqji1bpu7_i[];
extern const gm_tmpl_piece gm_tplablvqji1bpu7_p[];
extern const gm_spec *const gm_tplablvqji1bpu7_s[];
extern const gm_spec *const gm_tplaemahh05v026_s[];
extern const gm_spec *const gm_tplaggdk85jgg2m_s[];
extern const gm_spec *const gm_tplahe50smef36f_s[];
extern const uint32_t gm_tplai4t67ppan77_i[];
extern const uint32_t gm_tplalu8vhij0mma_i[];
extern const gm_tmpl gm_tplancpnb63qiq5;
extern const uint32_t gm_tplancpnb63qiq5_i[];
extern const gm_tmpl_piece gm_tplancpnb63qiq5_p[];
extern const gm_spec *const gm_tplancpnb63qiq5_s[];
extern const gm_spec *const gm_tplaoj5r4tauejk_s[];
extern const gm_tmpl gm_tplaos6tmpdtrie;
extern const uint32_t gm_tplaos6tmpdtrie_i[];
extern const gm_tmpl_piece gm_tplaos6tmpdtrie_p[];
extern const gm_spec *const gm_tplaos6tmpdtrie_s[];
extern const gm_tmpl gm_tplaq7jlj8i0s87;
extern const uint32_t gm_tplaq7jlj8i0s87_i[];
extern const gm_tmpl_piece gm_tplaq7jlj8i0s87_p[];
extern const gm_spec *const gm_tplaq7jlj8i0s87_s[];
extern const uint32_t gm_tplau4cbc1piuvn_i[];
extern const uint32_t gm_tplav4294nbj9c7_i[];
extern const uint32_t gm_tplb043ibme104j_i[];
extern const gm_tmpl gm_tplb05kqqtmbu7v;
extern const uint32_t gm_tplb05kqqtmbu7v_i[];
extern const gm_tmpl_piece gm_tplb05kqqtmbu7v_p[];
extern const gm_spec *const gm_tplb05kqqtmbu7v_s[];
extern const gm_tmpl_piece gm_tplb2gsdj8iioqj_p[];
extern const gm_tmpl gm_tplb52vln6fobrq;
extern const uint32_t gm_tplb52vln6fobrq_i[];
extern const gm_tmpl_piece gm_tplb52vln6fobrq_p[];
extern const gm_spec *const gm_tplb52vln6fobrq_s[];
extern const gm_spec *const gm_tplb899rpghqa93_s[];
extern const gm_tmpl gm_tplbbb2359ajcoh;
extern const uint32_t gm_tplbbb2359ajcoh_i[];
extern const gm_tmpl_piece gm_tplbbb2359ajcoh_p[];
extern const gm_spec *const gm_tplbbb2359ajcoh_s[];
extern const gm_tmpl gm_tplbds86ojmcoik;
extern const uint32_t gm_tplbds86ojmcoik_i[];
extern const gm_tmpl_piece gm_tplbds86ojmcoik_p[];
extern const gm_spec *const gm_tplbds86ojmcoik_s[];
extern const gm_tmpl_piece gm_tplbh7305mc9stu_p[];
extern const gm_tmpl_piece gm_tplbj3gvifc61li_p[];
extern const gm_tmpl gm_tplbk0b4mqvvcga;
extern const uint32_t gm_tplbk0b4mqvvcga_i[];
extern const gm_tmpl_piece gm_tplbk0b4mqvvcga_p[];
extern const gm_spec *const gm_tplbk0b4mqvvcga_s[];
extern const gm_tmpl_piece gm_tplbk128im3qlnl_p[];
extern const gm_tmpl gm_tplbk1k026jl879;
extern const uint32_t gm_tplbk1k026jl879_i[];
extern const gm_tmpl_piece gm_tplbk1k026jl879_p[];
extern const gm_spec *const gm_tplbk1k026jl879_s[];
extern const uint32_t gm_tplbo3vrh9egnst_i[];
extern const gm_tmpl_piece gm_tplbr0fi0201tmv_p[];
extern const uint32_t gm_tplbu8sthucqj1b_i[];
extern const gm_spec *const gm_tplbu8sthucqj1b_s[];
extern const gm_spec *const gm_tplc0d2186db2jt_s[];
extern const uint32_t gm_tplc0jhs849b438_i[];
extern const gm_tmpl gm_tplc1emmpcosf7b;
extern const uint32_t gm_tplc1emmpcosf7b_i[];
extern const gm_tmpl_piece gm_tplc1emmpcosf7b_p[];
extern const gm_spec *const gm_tplc1emmpcosf7b_s[];
extern const uint32_t gm_tplc1tlvqjnir84_i[];
extern const gm_spec *const gm_tplc1tlvqjnir84_s[];
extern const uint32_t gm_tplceihv99elj2t_i[];
extern const gm_spec *const gm_tplckqdtjm5kt6s_s[];
extern const gm_tmpl_piece gm_tplcn6c0fsph4j2_p[];
extern const gm_spec *const gm_tplcn6c0fsph4j2_s[];
extern const uint32_t gm_tplcodktjps2a5r_i[];
extern const uint32_t gm_tplcouqld11oeil_i[];
extern const uint32_t gm_tplcttkqubjcaqf_i[];
extern const uint32_t gm_tplcu2s09ea4ipp_i[];
extern const uint32_t gm_tplcum50jbi7oqd_i[];
extern const gm_tmpl_piece gm_tpld1hhk0kef14l_p[];
extern const gm_tmpl gm_tpld5inhq0v5s9r;
extern const uint32_t gm_tpld5inhq0v5s9r_i[];
extern const gm_tmpl_piece gm_tpld5inhq0v5s9r_p[];
extern const gm_spec *const gm_tpld5inhq0v5s9r_s[];
extern const uint32_t gm_tpld76me7t4lkag_i[];
extern const uint32_t gm_tpld8p6jllbv5ar_i[];
extern const uint32_t gm_tpld9ts015fint3_i[];
extern const gm_tmpl gm_tpldftt3jdrahlt;
extern const uint32_t gm_tpldftt3jdrahlt_i[];
extern const gm_tmpl_piece gm_tpldftt3jdrahlt_p[];
extern const gm_spec *const gm_tpldftt3jdrahlt_s[];
extern const gm_spec *const gm_tpldjbe17jhbkpg_s[];
extern const gm_spec *const gm_tpldlrsentitfg3_s[];
extern const gm_tmpl_piece gm_tpldm0f92v61rgi_p[];
extern const gm_tmpl_piece gm_tpldn8tr7ddtik6_p[];
extern const gm_tmpl gm_tpldq0sm30o8mph;
extern const uint32_t gm_tpldq0sm30o8mph_i[];
extern const gm_tmpl_piece gm_tpldq0sm30o8mph_p[];
extern const gm_spec *const gm_tpldq0sm30o8mph_s[];
extern const gm_tmpl_piece gm_tpldqjt9kdk4ntt_p[];
extern const gm_tmpl gm_tpldqr3c69jgnqi;
extern const uint32_t gm_tpldqr3c69jgnqi_i[];
extern const gm_tmpl_piece gm_tpldqr3c69jgnqi_p[];
extern const gm_spec *const gm_tpldqr3c69jgnqi_s[];
extern const gm_spec *const gm_tplds37t0q7le95_s[];
extern const gm_tmpl_piece gm_tpldt4nur6h705h_p[];
extern const gm_spec *const gm_tpldtv4ooqtkvgm_s[];
extern const gm_tmpl_piece gm_tple2rp5rj93mkj_p[];
extern const gm_tmpl gm_tple377dkn6pj7u;
extern const uint32_t gm_tple377dkn6pj7u_i[];
extern const gm_tmpl_piece gm_tple377dkn6pj7u_p[];
extern const gm_spec *const gm_tple377dkn6pj7u_s[];
extern const gm_tmpl_piece gm_tple4r1aumd134l_p[];
extern const gm_tmpl_piece gm_tple75bobdc6q0g_p[];
extern const uint32_t gm_tple7i0r0sg6sjs_i[];
extern const gm_tmpl gm_tple7qj0fr2tlub;
extern const uint32_t gm_tple7qj0fr2tlub_i[];
extern const gm_tmpl_piece gm_tple7qj0fr2tlub_p[];
extern const gm_spec *const gm_tple7qj0fr2tlub_s[];
extern const gm_tmpl gm_tple87ca4est7gh;
extern const uint32_t gm_tple87ca4est7gh_i[];
extern const gm_tmpl_piece gm_tple87ca4est7gh_p[];
extern const gm_spec *const gm_tple87ca4est7gh_s[];
extern const gm_tmpl gm_tplel5vi27dtinh;
extern const uint32_t gm_tplel5vi27dtinh_i[];
extern const gm_tmpl_piece gm_tplel5vi27dtinh_p[];
extern const gm_spec *const gm_tplel5vi27dtinh_s[];
extern const gm_spec *const gm_tplenbiibap8tk7_s[];
extern const gm_tmpl_piece gm_tplend28usp6tsd_p[];
extern const gm_spec *const gm_tplenpf051q0m4n_s[];
extern const gm_tmpl gm_tpleonu21sc9fi7;
extern const uint32_t gm_tpleonu21sc9fi7_i[];
extern const gm_tmpl_piece gm_tpleonu21sc9fi7_p[];
extern const gm_spec *const gm_tpleonu21sc9fi7_s[];
extern const gm_spec *const gm_tpleoop2177apvc_s[];
extern const gm_tmpl gm_tplep2l66hmuvrc;
extern const uint32_t gm_tplep2l66hmuvrc_i[];
extern const gm_tmpl_piece gm_tplep2l66hmuvrc_p[];
extern const gm_spec *const gm_tplep2l66hmuvrc_s[];
extern const uint32_t gm_tplepdvp8ofjal7_i[];
extern const uint32_t gm_tples1m1m9iv6b0_i[];
extern const uint32_t gm_tplf0gekbh2mtku_i[];
extern const gm_tmpl_piece gm_tplf3e41f3siie3_p[];
extern const gm_spec *const gm_tplf3e41f3siie3_s[];
extern const gm_tmpl_piece gm_tplf48rihumtlpr_p[];
extern const gm_spec *const gm_tplf579fe8ol0qp_s[];
extern const gm_tmpl_piece gm_tplf5ru0la4s49h_p[];
extern const gm_tmpl_piece gm_tplf9434bnahqi1_p[];
extern const uint32_t gm_tplf9jp9gfh0eik_i[];
extern const gm_tmpl_piece gm_tplfcj32ttpsd6a_p[];
extern const gm_spec *const gm_tplfcj32ttpsd6a_s[];
extern const gm_tmpl_piece gm_tplfeqb8rpdovoi_p[];
extern const gm_spec *const gm_tplfeqb8rpdovoi_s[];
extern const gm_tmpl gm_tplfgpjeqkl6ivg;
extern const uint32_t gm_tplfgpjeqkl6ivg_i[];
extern const gm_tmpl_piece gm_tplfgpjeqkl6ivg_p[];
extern const gm_spec *const gm_tplfgpjeqkl6ivg_s[];
extern const gm_tmpl_piece gm_tplfjobpnodgc6e_p[];
extern const gm_tmpl gm_tplfo19v5itil8t;
extern const uint32_t gm_tplfo19v5itil8t_i[];
extern const gm_tmpl_piece gm_tplfo19v5itil8t_p[];
extern const gm_spec *const gm_tplfo19v5itil8t_s[];
extern const gm_tmpl gm_tplfoosl93e8k5t;
extern const uint32_t gm_tplfoosl93e8k5t_i[];
extern const gm_tmpl_piece gm_tplfoosl93e8k5t_p[];
extern const gm_spec *const gm_tplfoosl93e8k5t_s[];
extern const gm_spec *const gm_tplfqk35ejq39la_s[];
extern const gm_spec *const gm_tplfrm74l83ht8l_s[];
extern const uint32_t gm_tplft0ecs37svcn_i[];
extern const gm_tmpl gm_tplfuin6hfnfo1c;
extern const uint32_t gm_tplfuin6hfnfo1c_i[];
extern const gm_tmpl_piece gm_tplfuin6hfnfo1c_p[];
extern const gm_spec *const gm_tplfuin6hfnfo1c_s[];
extern const gm_tmpl_piece gm_tplfvv1qe6os0le_p[];
extern const gm_tmpl gm_tplg21rd4as3ph6;
extern const uint32_t gm_tplg21rd4as3ph6_i[];
extern const gm_tmpl_piece gm_tplg21rd4as3ph6_p[];
extern const gm_spec *const gm_tplg21rd4as3ph6_s[];
extern const uint32_t gm_tplg33trjjbevq2_i[];
extern const gm_tmpl gm_tplg4866gcgr837;
extern const uint32_t gm_tplg4866gcgr837_i[];
extern const gm_tmpl_piece gm_tplg4866gcgr837_p[];
extern const gm_spec *const gm_tplg4866gcgr837_s[];
extern const gm_tmpl gm_tplgclcdp539fpt;
extern const uint32_t gm_tplgclcdp539fpt_i[];
extern const gm_tmpl_piece gm_tplgclcdp539fpt_p[];
extern const gm_spec *const gm_tplgclcdp539fpt_s[];
extern const gm_tmpl gm_tplgcrr0tu9874k;
extern const uint32_t gm_tplgcrr0tu9874k_i[];
extern const gm_tmpl_piece gm_tplgcrr0tu9874k_p[];
extern const gm_spec *const gm_tplgcrr0tu9874k_s[];
extern const gm_spec *const gm_tplge1jgdcvfbq1_s[];
extern const gm_tmpl_piece gm_tplggnuionimjk9_p[];
extern const gm_tmpl_piece gm_tplgism5t1v67p6_p[];
extern const gm_spec *const gm_tplgj9d3igk4i62_s[];
extern const gm_tmpl gm_tplgnobkmf75b9i;
extern const uint32_t gm_tplgnobkmf75b9i_i[];
extern const gm_tmpl_piece gm_tplgnobkmf75b9i_p[];
extern const gm_spec *const gm_tplgnobkmf75b9i_s[];
extern const gm_tmpl gm_tplgursfbit7uc3;
extern const uint32_t gm_tplgursfbit7uc3_i[];
extern const gm_tmpl_piece gm_tplgursfbit7uc3_p[];
extern const gm_spec *const gm_tplgursfbit7uc3_s[];
extern const gm_tmpl gm_tplgv9va17kt7ll;
extern const uint32_t gm_tplgv9va17kt7ll_i[];
extern const gm_tmpl_piece gm_tplgv9va17kt7ll_p[];
extern const gm_spec *const gm_tplgv9va17kt7ll_s[];
extern const uint32_t gm_tplh6c513o0038j_i[];
extern const gm_tmpl_piece gm_tplh7231rl9trm2_p[];
extern const uint32_t gm_tplhakpdnmel75a_i[];
extern const uint32_t gm_tplhciekfbsqng7_i[];
extern const uint32_t gm_tplhdf2rggj8gn6_i[];
extern const gm_spec *const gm_tplhgdgs8lv4h7d_s[];
extern const gm_tmpl_piece gm_tplhghj93ore8u2_p[];
extern const uint32_t gm_tplhkjcpttbsqt0_i[];
extern const uint32_t gm_tplhos3sjrj7v9v_i[];
extern const gm_tmpl gm_tplhq496kul059l;
extern const uint32_t gm_tplhq496kul059l_i[];
extern const gm_tmpl_piece gm_tplhq496kul059l_p[];
extern const gm_spec *const gm_tplhq496kul059l_s[];
extern const gm_tmpl_piece gm_tplht122d0ji4km_p[];
extern const gm_tmpl gm_tpli1qpa76dm073;
extern const uint32_t gm_tpli1qpa76dm073_i[];
extern const gm_tmpl_piece gm_tpli1qpa76dm073_p[];
extern const gm_spec *const gm_tpli1qpa76dm073_s[];
extern const uint32_t gm_tpli2ivqo4qj5ok_i[];
extern const gm_tmpl_piece gm_tpli2ivqo4qj5ok_p[];
extern const uint32_t gm_tpli2qk88n6tll4_i[];
extern const gm_tmpl_piece gm_tpli4rfoi75onhj_p[];
extern const uint32_t gm_tpli5qk7ba3cmgh_i[];
extern const gm_tmpl_piece gm_tpli7hldrrhg7sr_p[];
extern const gm_tmpl_piece gm_tplicuqpjvsak60_p[];
extern const gm_spec *const gm_tplicuqpjvsak60_s[];
extern const uint32_t gm_tplidcjkf79g8le_i[];
extern const gm_spec *const gm_tplidcjkf79g8le_s[];
extern const gm_spec *const gm_tpliig5tr0gjn5a_s[];
extern const uint32_t gm_tplikisll89mgrm_i[];
extern const gm_spec *const gm_tplilne6f8eq90i_s[];
extern const uint32_t gm_tplim7pg0q4u4tg_i[];
extern const gm_tmpl gm_tplin004j5gtkru;
extern const uint32_t gm_tplin004j5gtkru_i[];
extern const gm_tmpl_piece gm_tplin004j5gtkru_p[];
extern const gm_spec *const gm_tplin004j5gtkru_s[];
extern const uint32_t gm_tplir6i0jod9ogg_i[];
extern const gm_tmpl gm_tpliucrr7pqi5es;
extern const uint32_t gm_tpliucrr7pqi5es_i[];
extern const gm_tmpl_piece gm_tpliucrr7pqi5es_p[];
extern const gm_spec *const gm_tpliucrr7pqi5es_s[];
extern const uint32_t gm_tplivip1s1762gt_i[];
extern const gm_tmpl gm_tplj0gsm7o2gn84;
extern const uint32_t gm_tplj0gsm7o2gn84_i[];
extern const gm_tmpl_piece gm_tplj0gsm7o2gn84_p[];
extern const gm_spec *const gm_tplj0gsm7o2gn84_s[];
extern const gm_tmpl gm_tplj78420ela1cg;
extern const uint32_t gm_tplj78420ela1cg_i[];
extern const gm_tmpl_piece gm_tplj78420ela1cg_p[];
extern const gm_spec *const gm_tplj78420ela1cg_s[];
extern const uint32_t gm_tpljbuiab632ij7_i[];
extern const gm_spec *const gm_tpljc7kqi31f4d2_s[];
extern const gm_spec *const gm_tpljf9iocqf0fr6_s[];
extern const gm_tmpl gm_tpljg9idve5dgca;
extern const uint32_t gm_tpljg9idve5dgca_i[];
extern const gm_tmpl_piece gm_tpljg9idve5dgca_p[];
extern const gm_spec *const gm_tpljg9idve5dgca_s[];
extern const gm_tmpl gm_tpljlq7g92vhf83;
extern const uint32_t gm_tpljlq7g92vhf83_i[];
extern const gm_tmpl_piece gm_tpljlq7g92vhf83_p[];
extern const gm_spec *const gm_tpljlq7g92vhf83_s[];
extern const gm_spec *const gm_tpljnlsd7076tqd_s[];
extern const gm_tmpl gm_tpljp04bm7luf3o;
extern const uint32_t gm_tpljp04bm7luf3o_i[];
extern const gm_tmpl_piece gm_tpljp04bm7luf3o_p[];
extern const gm_spec *const gm_tpljp04bm7luf3o_s[];
extern const gm_tmpl_piece gm_tpljp2husef3b2l_p[];
extern const gm_tmpl_piece gm_tpljpjg7sv41er0_p[];
extern const uint32_t gm_tpljt2av4h7c132_i[];
extern const gm_tmpl gm_tpljucl1tv02je2;
extern const uint32_t gm_tpljucl1tv02je2_i[];
extern const gm_tmpl_piece gm_tpljucl1tv02je2_p[];
extern const gm_spec *const gm_tpljucl1tv02je2_s[];
extern const gm_tmpl_piece gm_tplk1dctbs79mmk_p[];
extern const gm_tmpl gm_tplk5o80h990o81;
extern const uint32_t gm_tplk5o80h990o81_i[];
extern const gm_tmpl_piece gm_tplk5o80h990o81_p[];
extern const gm_spec *const gm_tplk5o80h990o81_s[];
extern const gm_tmpl_piece gm_tplk5t5jhqqvnff_p[];
extern const gm_tmpl_piece gm_tplkg3pomogcrsa_p[];
extern const gm_spec *const gm_tplkjc1g73er3ub_s[];
extern const gm_tmpl_piece gm_tplknu1chv781cc_p[];
extern const uint32_t gm_tplkv0rjh54m5gn_i[];
extern const uint32_t gm_tpll487d6t52m4g_i[];
extern const gm_spec *const gm_tpll6ilme09pr0p_s[];
extern const gm_spec *const gm_tpll6udkhd3c609_s[];
extern const gm_spec *const gm_tpll733hu18149l_s[];
extern const gm_tmpl gm_tplld08lp5kl07i;
extern const uint32_t gm_tplld08lp5kl07i_i[];
extern const gm_tmpl_piece gm_tplld08lp5kl07i_p[];
extern const gm_spec *const gm_tplld08lp5kl07i_s[];
extern const gm_tmpl gm_tplld9eu0oenqb7;
extern const uint32_t gm_tplld9eu0oenqb7_i[];
extern const gm_tmpl_piece gm_tplld9eu0oenqb7_p[];
extern const gm_spec *const gm_tplld9eu0oenqb7_s[];
extern const uint32_t gm_tpllhakq7glhf9r_i[];
extern const gm_tmpl_piece gm_tpllhakq7glhf9r_p[];
extern const gm_spec *const gm_tpllhk8pmjfso1j_s[];
extern const gm_tmpl gm_tplljgqo309tg8i;
extern const uint32_t gm_tplljgqo309tg8i_i[];
extern const gm_tmpl_piece gm_tplljgqo309tg8i_p[];
extern const gm_spec *const gm_tplljgqo309tg8i_s[];
extern const gm_spec *const gm_tpllmseu8g0oa4p_s[];
extern const uint32_t gm_tpllnpq25q3a5a4_i[];
extern const gm_tmpl gm_tplloue1uueuiig;
extern const uint32_t gm_tplloue1uueuiig_i[];
extern const gm_tmpl_piece gm_tplloue1uueuiig_p[];
extern const gm_spec *const gm_tplloue1uueuiig_s[];
extern const gm_tmpl_piece gm_tpllp752obmvr55_p[];
extern const gm_tmpl gm_tpllvdurmh7ms7p;
extern const uint32_t gm_tpllvdurmh7ms7p_i[];
extern const gm_tmpl_piece gm_tpllvdurmh7ms7p_p[];
extern const gm_spec *const gm_tpllvdurmh7ms7p_s[];
extern const gm_tmpl gm_tplm26197gg11b1;
extern const uint32_t gm_tplm26197gg11b1_i[];
extern const gm_tmpl_piece gm_tplm26197gg11b1_p[];
extern const gm_spec *const gm_tplm26197gg11b1_s[];
extern const gm_spec *const gm_tplm2m182mt5ljj_s[];
extern const uint32_t gm_tplm3a458dq976v_i[];
extern const gm_tmpl gm_tplm3f7baid20me;
extern const uint32_t gm_tplm3f7baid20me_i[];
extern const gm_tmpl_piece gm_tplm3f7baid20me_p[];
extern const gm_spec *const gm_tplm3f7baid20me_s[];
extern const uint32_t gm_tplm61d8mlvmepm_i[];
extern const gm_spec *const gm_tplm61d8mlvmepm_s[];
extern const gm_tmpl_piece gm_tplm7tetbq1snr9_p[];
extern const uint32_t gm_tplm9hj31tk9ip4_i[];
extern const gm_spec *const gm_tplmekan10d5buf_s[];
extern const gm_spec *const gm_tplmjku4vg3eupf_s[];
extern const uint32_t gm_tplmjp2t6uo60tb_i[];
extern const gm_tmpl gm_tplmkgblgbo7imb;
extern const uint32_t gm_tplmkgblgbo7imb_i[];
extern const gm_tmpl_piece gm_tplmkgblgbo7imb_p[];
extern const gm_spec *const gm_tplmkgblgbo7imb_s[];
extern const gm_tmpl_piece gm_tplmm5mgnjalbfr_p[];
extern const gm_tmpl gm_tplmo7la5fccbum;
extern const uint32_t gm_tplmo7la5fccbum_i[];
extern const gm_tmpl_piece gm_tplmo7la5fccbum_p[];
extern const gm_spec *const gm_tplmo7la5fccbum_s[];
extern const gm_spec *const gm_tplmtbqa0nc7h18_s[];
extern const gm_spec *const gm_tpln3iqs8rl9pjm_s[];
extern const gm_spec *const gm_tpln3oiikkmeckc_s[];
extern const gm_tmpl_piece gm_tpln4hlddpv31vi_p[];
extern const gm_tmpl gm_tpln7alt1hrab2m;
extern const uint32_t gm_tpln7alt1hrab2m_i[];
extern const gm_tmpl_piece gm_tpln7alt1hrab2m_p[];
extern const gm_spec *const gm_tpln7alt1hrab2m_s[];
extern const gm_tmpl_piece gm_tpln94s9is0j4f3_p[];
extern const gm_spec *const gm_tplnc4en2s3t0da_s[];
extern const gm_tmpl_piece gm_tplncm14tpa4cdg_p[];
extern const gm_tmpl_piece gm_tplngsd5kcuu6fv_p[];
extern const gm_spec *const gm_tplnhago9qukj35_s[];
extern const gm_tmpl gm_tplni8hldscvkpt;
extern const uint32_t gm_tplni8hldscvkpt_i[];
extern const gm_tmpl_piece gm_tplni8hldscvkpt_p[];
extern const gm_spec *const gm_tplni8hldscvkpt_s[];
extern const gm_tmpl gm_tplnitaca1dp5li;
extern const uint32_t gm_tplnitaca1dp5li_i[];
extern const gm_tmpl_piece gm_tplnitaca1dp5li_p[];
extern const gm_spec *const gm_tplnitaca1dp5li_s[];
extern const gm_tmpl gm_tplnko388ar3ptd;
extern const uint32_t gm_tplnko388ar3ptd_i[];
extern const gm_tmpl_piece gm_tplnko388ar3ptd_p[];
extern const gm_spec *const gm_tplnko388ar3ptd_s[];
extern const gm_spec *const gm_tplnlqa25lecq48_s[];
extern const uint32_t gm_tplnnqg0hvtcqac_i[];
extern const gm_tmpl_piece gm_tplnnqg0hvtcqac_p[];
extern const gm_tmpl_piece gm_tplno0m596p67h3_p[];
extern const gm_spec *const gm_tplno0m596p67h3_s[];
extern const gm_spec *const gm_tplnqsd884dfb2a_s[];
extern const gm_tmpl gm_tplnrfprs01gfmj;
extern const uint32_t gm_tplnrfprs01gfmj_i[];
extern const gm_tmpl_piece gm_tplnrfprs01gfmj_p[];
extern const gm_spec *const gm_tplnrfprs01gfmj_s[];
extern const gm_tmpl gm_tplntci9ovg2hdj;
extern const uint32_t gm_tplntci9ovg2hdj_i[];
extern const gm_tmpl_piece gm_tplntci9ovg2hdj_p[];
extern const gm_spec *const gm_tplntci9ovg2hdj_s[];
extern const gm_tmpl gm_tplo203818ggfa8;
extern const uint32_t gm_tplo203818ggfa8_i[];
extern const gm_tmpl_piece gm_tplo203818ggfa8_p[];
extern const gm_spec *const gm_tplo203818ggfa8_s[];
extern const uint32_t gm_tplo2fstigc8bcf_i[];
extern const gm_tmpl_piece gm_tplo2fstigc8bcf_p[];
extern const gm_tmpl gm_tplo4cs7gli8ts2;
extern const uint32_t gm_tplo4cs7gli8ts2_i[];
extern const gm_tmpl_piece gm_tplo4cs7gli8ts2_p[];
extern const gm_spec *const gm_tplo4cs7gli8ts2_s[];
extern const gm_tmpl gm_tplo5614u5649ka;
extern const uint32_t gm_tplo5614u5649ka_i[];
extern const gm_tmpl_piece gm_tplo5614u5649ka_p[];
extern const gm_spec *const gm_tplo5614u5649ka_s[];
extern const uint32_t gm_tplo867268s51oj_i[];
extern const gm_tmpl gm_tploa995k06npbj;
extern const uint32_t gm_tploa995k06npbj_i[];
extern const gm_tmpl_piece gm_tploa995k06npbj_p[];
extern const gm_spec *const gm_tploa995k06npbj_s[];
extern const uint32_t gm_tplod1bbc3c9s5j_i[];
extern const gm_tmpl gm_tplodcipjau6eqr;
extern const uint32_t gm_tplodcipjau6eqr_i[];
extern const gm_tmpl_piece gm_tplodcipjau6eqr_p[];
extern const gm_spec *const gm_tplodcipjau6eqr_s[];
extern const gm_tmpl gm_tplogq0vb9du4ii;
extern const uint32_t gm_tplogq0vb9du4ii_i[];
extern const gm_tmpl_piece gm_tplogq0vb9du4ii_p[];
extern const gm_spec *const gm_tplogq0vb9du4ii_s[];
extern const uint32_t gm_tploh8l9phm91d3_i[];
extern const gm_tmpl gm_tploj4uaptg6qnk;
extern const uint32_t gm_tploj4uaptg6qnk_i[];
extern const gm_tmpl_piece gm_tploj4uaptg6qnk_p[];
extern const gm_spec *const gm_tploj4uaptg6qnk_s[];
extern const gm_tmpl_piece gm_tplom6fga2t4kfv_p[];
extern const gm_tmpl gm_tplomrgvu31uqof;
extern const uint32_t gm_tplomrgvu31uqof_i[];
extern const gm_tmpl_piece gm_tplomrgvu31uqof_p[];
extern const gm_spec *const gm_tplomrgvu31uqof_s[];
extern const gm_spec *const gm_tplorj2ck0ovl7t_s[];
extern const gm_spec *const gm_tplovoda71kp04v_s[];
extern const gm_tmpl_piece gm_tplp21batijmilu_p[];
extern const uint32_t gm_tplp4f8nloo6fdo_i[];
extern const uint32_t gm_tplp93m8c6u3nrp_i[];
extern const gm_tmpl_piece gm_tplp98fsht4k706_p[];
extern const uint32_t gm_tplpe5hifub5ms7_i[];
extern const gm_tmpl gm_tplpehi2hdi7j7m;
extern const uint32_t gm_tplpehi2hdi7j7m_i[];
extern const gm_tmpl_piece gm_tplpehi2hdi7j7m_p[];
extern const gm_spec *const gm_tplpehi2hdi7j7m_s[];
extern const gm_tmpl gm_tplpgeniqejbt43;
extern const uint32_t gm_tplpgeniqejbt43_i[];
extern const gm_tmpl_piece gm_tplpgeniqejbt43_p[];
extern const gm_spec *const gm_tplpgeniqejbt43_s[];
extern const uint32_t gm_tplpjjba8pqbhe2_i[];
extern const uint32_t gm_tplpkvu14cg936d_i[];
extern const gm_tmpl gm_tplplkqcb01ocrd;
extern const uint32_t gm_tplplkqcb01ocrd_i[];
extern const gm_tmpl_piece gm_tplplkqcb01ocrd_p[];
extern const gm_spec *const gm_tplplkqcb01ocrd_s[];
extern const uint32_t gm_tplpntqck8i8f5b_i[];
extern const gm_spec *const gm_tplppejvmdhpinm_s[];
extern const gm_spec *const gm_tplpqhpj0im1h7j_s[];
extern const gm_tmpl_piece gm_tplpqtqehhhq7oj_p[];
extern const gm_tmpl_piece gm_tplpvmvg9ce66cu_p[];
extern const uint32_t gm_tplq11qqgpg1tv1_i[];
extern const gm_tmpl gm_tplq11vafeh61qd;
extern const uint32_t gm_tplq11vafeh61qd_i[];
extern const gm_tmpl_piece gm_tplq11vafeh61qd_p[];
extern const gm_spec *const gm_tplq11vafeh61qd_s[];
extern const gm_tmpl gm_tplq2jm9n7vekeo;
extern const uint32_t gm_tplq2jm9n7vekeo_i[];
extern const gm_tmpl_piece gm_tplq2jm9n7vekeo_p[];
extern const gm_spec *const gm_tplq2jm9n7vekeo_s[];
extern const uint32_t gm_tplq75gqr5tvlmd_i[];
extern const gm_tmpl gm_tplq7f1db7of7bn;
extern const uint32_t gm_tplq7f1db7of7bn_i[];
extern const gm_tmpl_piece gm_tplq7f1db7of7bn_p[];
extern const gm_spec *const gm_tplq7f1db7of7bn_s[];
extern const gm_spec *const gm_tplqbtvqd3a4g25_s[];
extern const gm_spec *const gm_tplqd2g84l5ne39_s[];
extern const gm_tmpl_piece gm_tplqg9a6t74ffg7_p[];
extern const gm_spec *const gm_tplqhugo4i82obv_s[];
extern const gm_spec *const gm_tplqjo10upi8bs6_s[];
extern const gm_tmpl_piece gm_tplqnau1elkkogs_p[];
extern const gm_tmpl gm_tplqp3jlt332oq5;
extern const uint32_t gm_tplqp3jlt332oq5_i[];
extern const gm_tmpl_piece gm_tplqp3jlt332oq5_p[];
extern const gm_spec *const gm_tplqp3jlt332oq5_s[];
extern const gm_tmpl gm_tplqpg9790rv4ki;
extern const uint32_t gm_tplqpg9790rv4ki_i[];
extern const gm_tmpl_piece gm_tplqpg9790rv4ki_p[];
extern const gm_spec *const gm_tplqpg9790rv4ki_s[];
extern const gm_tmpl_piece gm_tplqrfpl6ht82bm_p[];
extern const uint32_t gm_tplqstpsk3jkk1c_i[];
extern const gm_tmpl gm_tplr1if0cs3oolt;
extern const uint32_t gm_tplr1if0cs3oolt_i[];
extern const gm_tmpl_piece gm_tplr1if0cs3oolt_p[];
extern const gm_spec *const gm_tplr1if0cs3oolt_s[];
extern const uint32_t gm_tplr8vkqgn7raqo_i[];
extern const gm_tmpl_piece gm_tplrcurrnquacuf_p[];
extern const gm_tmpl_piece gm_tplrevi9h2gqsrg_p[];
extern const gm_spec *const gm_tplrivm1rlf1ps3_s[];
extern const gm_tmpl_piece gm_tplrkvt0j8tqlqg_p[];
extern const gm_spec *const gm_tplrmoc4ag4eqrb_s[];
extern const uint32_t gm_tplrodjuj3fgmsa_i[];
extern const gm_tmpl_piece gm_tplrqgv2l0evbdg_p[];
extern const uint32_t gm_tplrsdjn4cifhr9_i[];
extern const gm_spec *const gm_tplrsj391bsgr1p_s[];
extern const gm_tmpl gm_tplrvl1hqu8hbkh;
extern const uint32_t gm_tplrvl1hqu8hbkh_i[];
extern const gm_tmpl_piece gm_tplrvl1hqu8hbkh_p[];
extern const gm_spec *const gm_tplrvl1hqu8hbkh_s[];
extern const uint32_t gm_tpls2ou5a11vcn7_i[];
extern const gm_tmpl gm_tpls5kpq7mskrde;
extern const uint32_t gm_tpls5kpq7mskrde_i[];
extern const gm_tmpl_piece gm_tpls5kpq7mskrde_p[];
extern const gm_spec *const gm_tpls5kpq7mskrde_s[];
extern const gm_spec *const gm_tpls80s4u4ujepk_s[];
extern const uint32_t gm_tpls8octb03drbp_i[];
extern const gm_tmpl_piece gm_tpls8vhh9grl4kc_p[];
extern const uint32_t gm_tplsa4s74k8e6ci_i[];
extern const gm_tmpl_piece gm_tplsa4s74k8e6ci_p[];
extern const gm_tmpl_piece gm_tplsb492k540eai_p[];
extern const gm_spec *const gm_tplsbregmem9vqn_s[];
extern const uint32_t gm_tplsc9pqkp31v7e_i[];
extern const gm_tmpl gm_tplsfrupsaoln3v;
extern const uint32_t gm_tplsfrupsaoln3v_i[];
extern const gm_tmpl_piece gm_tplsfrupsaoln3v_p[];
extern const gm_spec *const gm_tplsfrupsaoln3v_s[];
extern const uint32_t gm_tplsgvij0kno35k_i[];
extern const gm_tmpl_piece gm_tplsh15opdodgmp_p[];
extern const gm_tmpl gm_tplsil8jb9ng0ao;
extern const uint32_t gm_tplsil8jb9ng0ao_i[];
extern const gm_tmpl_piece gm_tplsil8jb9ng0ao_p[];
extern const gm_spec *const gm_tplsil8jb9ng0ao_s[];
extern const gm_spec *const gm_tplsium7cte609m_s[];
extern const gm_spec *const gm_tplsk61arhvk7g4_s[];
extern const gm_tmpl_piece gm_tplska2t1f86rr8_p[];
extern const gm_spec *const gm_tplsl1s2bnhtmnn_s[];
extern const uint32_t gm_tplsnlr78cvfrao_i[];
extern const gm_tmpl_piece gm_tplso3hs27fd4l4_p[];
extern const gm_tmpl gm_tplsogg2sp0m9p9;
extern const uint32_t gm_tplsogg2sp0m9p9_i[];
extern const gm_tmpl_piece gm_tplsogg2sp0m9p9_p[];
extern const gm_spec *const gm_tplsogg2sp0m9p9_s[];
extern const gm_spec *const gm_tplsr04d24s66dg_s[];
extern const gm_spec *const gm_tplsrms2036pbmr_s[];
extern const gm_tmpl_piece gm_tplsrr2cfplv9ff_p[];
extern const gm_spec *const gm_tplsrr43aau9tgs_s[];
extern const gm_tmpl_piece gm_tplt1555ki49he5_p[];
extern const uint32_t gm_tplt320ru9bfpdd_i[];
extern const gm_tmpl gm_tplt392n8hqfhn9;
extern const uint32_t gm_tplt392n8hqfhn9_i[];
extern const gm_tmpl_piece gm_tplt392n8hqfhn9_p[];
extern const gm_spec *const gm_tplt392n8hqfhn9_s[];
extern const gm_tmpl gm_tplt71r3qrvms75;
extern const uint32_t gm_tplt71r3qrvms75_i[];
extern const gm_tmpl_piece gm_tplt71r3qrvms75_p[];
extern const gm_spec *const gm_tplt71r3qrvms75_s[];
extern const gm_spec *const gm_tplt7tm5142l0mh_s[];
extern const gm_tmpl gm_tpltdbm1hrk9ig9;
extern const uint32_t gm_tpltdbm1hrk9ig9_i[];
extern const gm_tmpl_piece gm_tpltdbm1hrk9ig9_p[];
extern const gm_spec *const gm_tpltdbm1hrk9ig9_s[];
extern const gm_tmpl gm_tpltdh9l4qjtpek;
extern const uint32_t gm_tpltdh9l4qjtpek_i[];
extern const gm_tmpl_piece gm_tpltdh9l4qjtpek_p[];
extern const gm_spec *const gm_tpltdh9l4qjtpek_s[];
extern const uint32_t gm_tplteu0ijrjjsvv_i[];
extern const uint32_t gm_tpltnckk4rc73ud_i[];
extern const gm_tmpl gm_tpltng0q64u6p80;
extern const uint32_t gm_tpltng0q64u6p80_i[];
extern const gm_tmpl_piece gm_tpltng0q64u6p80_p[];
extern const gm_spec *const gm_tpltng0q64u6p80_s[];
extern const gm_spec *const gm_tpltntsi389cfqq_s[];
extern const gm_tmpl gm_tpltnu092iqmfdd;
extern const uint32_t gm_tpltnu092iqmfdd_i[];
extern const gm_tmpl_piece gm_tpltnu092iqmfdd_p[];
extern const gm_spec *const gm_tpltnu092iqmfdd_s[];
extern const gm_spec *const gm_tplts1d4nefj5gf_s[];
extern const uint32_t gm_tplu03n8r1ga123_i[];
extern const gm_tmpl_piece gm_tplu0ijdfgp8vs3_p[];
extern const gm_tmpl gm_tplu272587ugnvi;
extern const uint32_t gm_tplu272587ugnvi_i[];
extern const gm_tmpl_piece gm_tplu272587ugnvi_p[];
extern const gm_spec *const gm_tplu272587ugnvi_s[];
extern const uint32_t gm_tplu49icuspir05_i[];
extern const gm_tmpl gm_tplu5a7am6918r4;
extern const uint32_t gm_tplu5a7am6918r4_i[];
extern const gm_tmpl_piece gm_tplu5a7am6918r4_p[];
extern const gm_spec *const gm_tplu5a7am6918r4_s[];
extern const gm_tmpl gm_tplu7k4jvnnpqko;
extern const uint32_t gm_tplu7k4jvnnpqko_i[];
extern const gm_tmpl_piece gm_tplu7k4jvnnpqko_p[];
extern const gm_spec *const gm_tplu7k4jvnnpqko_s[];
extern const gm_spec *const gm_tplu9669cm9mqja_s[];
extern const gm_spec *const gm_tpluc9sbr66n218_s[];
extern const gm_tmpl_piece gm_tplucd2r10hh63v_p[];
extern const gm_spec *const gm_tplucd2r10hh63v_s[];
extern const uint32_t gm_tpludt9aee4n14r_i[];
extern const gm_tmpl gm_tplugm36655v1ns;
extern const uint32_t gm_tplugm36655v1ns_i[];
extern const gm_tmpl_piece gm_tplugm36655v1ns_p[];
extern const gm_spec *const gm_tplugm36655v1ns_s[];
extern const gm_spec *const gm_tpluhfd3hvppdji_s[];
extern const uint32_t gm_tplujvihvrjm2o2_i[];
extern const gm_spec *const gm_tpluoji9akrnj9c_s[];
extern const gm_spec *const gm_tpluue9jh13g9df_s[];
extern const gm_tmpl_piece gm_tplv28pi7i8vk84_p[];
extern const uint32_t gm_tplv8s8fgl2lggu_i[];
extern const gm_spec *const gm_tplvcccam8nulr1_s[];
extern const gm_tmpl gm_tplvi7pmohm1ihu;
extern const uint32_t gm_tplvi7pmohm1ihu_i[];
extern const gm_tmpl_piece gm_tplvi7pmohm1ihu_p[];
extern const gm_spec *const gm_tplvi7pmohm1ihu_s[];
extern const gm_tmpl_piece gm_tplvkf7arb107q2_p[];
extern const gm_tmpl_piece gm_tplvl1jqbb33ag2_p[];
extern const gm_spec *const gm_tplvonunpuh0kn8_s[];
extern const uint32_t gm_tplvp8cbldhvmbl_i[];
extern const uint32_t gm_tplvqpq1chrhvno_i[];
extern const gm_spec *const gm_tplvvra4j0j9pnt_s[];
extern const gm_type gm_ty467d5cm1d5;
extern const gm_variant gm_tybqb4gb1d92_v[];
extern const gm_type gm_tyehhdtpeti1;
extern const gm_variant gm_tyehhdtpeti1_v[];
extern const gm_type gm_tyg63o53ar52;
extern const gm_variant gm_tyg63o53ar52_v[];
extern const gm_type gm_tyqqajgod2bb;
extern const gm_variant gm_tysgeom7733j_v[];
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_1avb45k(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_1avb45k F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 82u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            gm_b16_8 t5 = gm_l1;
            gm_b16_8 t6;
            GM_ST(void *, (uint8_t *)&t6, (void *)(gm_snenkhfev166s));
            GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(2));
            uint8_t t7 = (gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
            if (t7) {
                uint8_t t8 = 0;
                ((struct gm_fr_leaves_directory_kq5llq4 *)((&F.h)->up))->ret = ((uint8_t)1);
                gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t8;
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_src3s76fqo1a9jk, 130, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_jhm4cip(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_jhm4cip F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* p */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_for_body_ukps8ob *)((&F.h)->up))->l2);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 170, 9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_li1e9pi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_li1e9pi F;
    gm_b16_8 gm_l0; /* <item> */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_check_link_glakqpq *)((&F.h)->up))->l3));
            uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
            if (o6) gm_trap("integer overflow in `+`", gm_srcbq9k9kvdokbf, 266, 36);
            uint64_t t7 = r5;
            GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_check_link_glakqpq *)((&F.h)->up))->l3), t7);
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 266, 5);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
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
const char gm_src0s0aq2lhn254[] = "compiler/load/core.gm";
const char gm_src2n2ugogq2cq2[] = "compiler/repl/report.gm";
const char gm_src361hl447ggcv[] = "compiler/fix/fix.gm";
const char gm_src3a4t4bi1ba85[] = "compiler/check/index.gm";
const char gm_src41vqrhgekac9[] = "compiler/syntax/token.gm";
const char gm_src69n5c58f170g[] = "compiler/manual/manual.gm";
const char gm_srcfsgd7am8l08o[] = "compiler/manual/search.gm";
const char gm_srcgfglnv8p059r[] = "compiler/diag/diag.gm";
const char gm_srcht195tfrfuqo[] = "compiler/cgen/names.gm";
const char gm_srci09ctgf0djoe[] = "compiler/check/mathvec.gm";
const char gm_srciagdq75um1d5[] = "compiler/doc/collect.gm";
const char gm_srcib2fud1eu3hn[] = "compiler/interp/vm_lir_place.gm";
const char gm_srcjc9t03tu0avh[] = "lib/std/encoding/hex/hex.gm";
const char gm_srckqq23s76kk95[] = "compiler/cgen/lirc_ctrl.gm";
const char gm_srcl43af23eher3[] = "compiler/check/fnlit.gm";
const char gm_srcn6q5fuum979p[] = "compiler/syntax/dump.gm";
const char gm_srco9vbah234t6e[] = "compiler/lint/checked.gm";
const char gm_srcqp133sovb148[] = "compiler/repl/session.gm";
const char gm_srcrorgjlg51brd[] = "compiler/check/generic.gm";
const char gm_srcu88u81mgf56v[] = "compiler/check/dead.gm";
const char gm_srcush70170kjg3[] = "compiler/sema/dump.gm";
const char gm_srcuvj7t66sp6i8[] = "compiler/cgen/safe.gm";
const gm_c66tv9kq8na_t gm_c66tv9kq8na[1] __attribute__((aligned(8))) = {{(const void *)(gm_c64sa63uljg), {1,0,0,0,0,0,0,0}, (const void *)(gm_cp3vdr1lhrm), {3,0,0,0,0,0,0,0}, (const void *)(gm_c0nre4icjau), {1,0,0,0,0,0,0,0}, (const void *)(gm_cu0b9l65c0v), {1,0,0,0,0,0,0,0}, (const void *)(gm_cnkg4pj33ln), {1,0,0,0,0,0,0,0}, (const void *)(gm_cos4i51m3eh), {4,0,0,0,0,0,0,0}, (const void *)(gm_ctlupmqng6n), {8,0,0,0,0,0,0,0}, (const void *)(gm_c3kocbd3l5h), {4,0,0,0,0,0,0,0}, (const void *)(gm_ccln5rkhiat), {4,0,0,0,0,0,0,0}, (const void *)(gm_ci7nr7ssi4g), {5,0,0,0,0,0,0,0}, (const void *)(gm_c6bqo8ii8vq), {7,0,0,0,0,0,0,0}, (const void *)(gm_cdhp3orov5g), {5,0,0,0,0,0,0,0}, (const void *)(gm_cg59ak5330k), {6,0,0,0,0,0,0,0}}};
const gm_c7983l5vkhl_t gm_c7983l5vkhl[1] __attribute__((aligned(8))) = {{(const void *)(gm_cf61b9g709r), {0,0,0,0,0,0,0,0}}};
const gm_c8nggig81m0_t gm_c8nggig81m0[1] __attribute__((aligned(8))) = {{(const void *)(gm_c4defuocam2), {0,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_10_t gm_cgsmfcq937e_10[1] __attribute__((aligned(8))) = {{(const void *)(gm_c2op939ds8p), {12,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_2_t gm_cgsmfcq937e_2[1] __attribute__((aligned(8))) = {{(const void *)(gm_c699d0m66pa), {0,0,0,0,0,0,0,0}}};
const gm_cgsmfcq937e_9_t gm_cgsmfcq937e_9[1] __attribute__((aligned(8))) = {{(const void *)(gm_ct1f6lcqdii), {0,0,0,0,0,0,0,0}}};
const gm_cl2be5u9pqk_t gm_cl2be5u9pqk[1] __attribute__((aligned(8))) = {{(const void *)(gm_cf5loitcbc7), {13,0,0,0,0,0,0,0}}};
const gm_clkdg6jbli4_t gm_clkdg6jbli4[1] __attribute__((aligned(8))) = {{(const void *)(gm_c1cb3lujqna), {198,4,0,0,0,0,0,0}}};
const gm_cp0utnbgndu_t gm_cp0utnbgndu[1] __attribute__((aligned(8))) = {{(const void *)(gm_chi829lc7qj), {0,0,0,0,0,0,0,0}}};
const gm_cp6e9le2s3b_t gm_cp6e9le2s3b[1] __attribute__((aligned(8))) = {{(const void *)(gm_cv85als48bd), {14,0,0,0,0,0,0,0}, (const void *)(gm_cjq99pesus8), {12,0,0,0,0,0,0,0}, (const void *)(gm_ci223akpfkn), {16,0,0,0,0,0,0,0}, (const void *)(gm_cd7i6q5c116), {16,0,0,0,0,0,0,0}, (const void *)(gm_cqcti7qn63p), {15,0,0,0,0,0,0,0}, (const void *)(gm_cjefihoe3rr), {17,0,0,0,0,0,0,0}, (const void *)(gm_ci2iqof1473), {7,0,0,0,0,0,0,0}, (const void *)(gm_cgh4vmvnuqq), {19,0,0,0,0,0,0,0}, (const void *)(gm_cs2roo8gi9d), {18,0,0,0,0,0,0,0}, (const void *)(gm_cjkjej9frod), {19,0,0,0,0,0,0,0}, (const void *)(gm_cb1bjqupj4a), {16,0,0,0,0,0,0,0}, (const void *)(gm_cgf671q5abp), {24,0,0,0,0,0,0,0}, (const void *)(gm_cv0s60hn8q1), {24,0,0,0,0,0,0,0}, (const void *)(gm_cuv6pqgi5rj), {23,0,0,0,0,0,0,0}, (const void *)(gm_cpro33tbbgd), {23,0,0,0,0,0,0,0}, (const void *)(gm_cskgkbfke8r), {7,0,0,0,0,0,0,0}, (const void *)(gm_ck88viuse17), {11,0,0,0,0,0,0,0}, (const void *)(gm_cc528pfc0ba), {12,0,0,0,0,0,0,0}, (const void *)(gm_c68uhc73qvb), {12,0,0,0,0,0,0,0}, (const void *)(gm_cm5p6qi1orb), {12,0,0,0,0,0,0,0}, (const void *)(gm_cllaloc6sik), {12,0,0,0,0,0,0,0}, (const void *)(gm_cpe457atvr4), {8,0,0,0,0,0,0,0}, (const void *)(gm_c7n1f8euoe1), {9,0,0,0,0,0,0,0}, (const void *)(gm_cklb4dbvuld), {15,0,0,0,0,0,0,0}, (const void *)(gm_chbia2vdp3k), {15,0,0,0,0,0,0,0}, (const void *)(gm_c9t4n7mh0lq), {14,0,0,0,0,0,0,0}, (const void *)(gm_c6ds7o5p0dl), {12,0,0,0,0,0,0,0}, (const void *)(gm_cisccfblppd), {12,0,0,0,0,0,0,0}, (const void *)(gm_ck59a4ecfbc), {5,0,0,0,0,0,0,0}, (const void *)(gm_ceuvetpfmu1), {9,0,0,0,0,0,0,0}, (const void *)(gm_ckktjln24es), {6,0,0,0,0,0,0,0}, (const void *)(gm_c4s196taj87), {13,0,0,0,0,0,0,0}, (const void *)(gm_ctqfs7gq3sv), {11,0,0,0,0,0,0,0}, (const void *)(gm_c2ffvsm9gs4), {11,0,0,0,0,0,0,0}, (const void *)(gm_cjle7e3h4j4), {9,0,0,0,0,0,0,0}, (const void *)(gm_c5b41g3fbf5), {14,0,0,0,0,0,0,0}, (const void *)(gm_c1asbstbtf2), {6,0,0,0,0,0,0,0}, (const void *)(gm_c0spps9dvt3), {9,0,0,0,0,0,0,0}, (const void *)(gm_cujl0miu8ut), {13,0,0,0,0,0,0,0}, (const void *)(gm_cq0ugh8fbun), {12,0,0,0,0,0,0,0}, (const void *)(gm_cpqnu0bp8dh), {11,0,0,0,0,0,0,0}, (const void *)(gm_cev5rda6e2v), {9,0,0,0,0,0,0,0}, (const void *)(gm_ciia4m9tqv8), {10,0,0,0,0,0,0,0}, (const void *)(gm_cta950vo3bk), {12,0,0,0,0,0,0,0}, (const void *)(gm_ccfd3o5fgtk), {10,0,0,0,0,0,0,0}, (const void *)(gm_c51h2a975nm), {15,0,0,0,0,0,0,0}, (const void *)(gm_ckq1gt8akee), {12,0,0,0,0,0,0,0}, (const void *)(gm_cagfleu9fci), {10,0,0,0,0,0,0,0}, (const void *)(gm_c72qoat2dt1), {14,0,0,0,0,0,0,0}, (const void *)(gm_ciq7897ja75), {9,0,0,0,0,0,0,0}, (const void *)(gm_cefchqjjr9i), {10,0,0,0,0,0,0,0}, (const void *)(gm_cm3oujaa22u), {13,0,0,0,0,0,0,0}, (const void *)(gm_cuvjh29r7mm), {12,0,0,0,0,0,0,0}, (const void *)(gm_c9b2t6lu6lt), {15,0,0,0,0,0,0,0}, (const void *)(gm_c4jo1ru98ne), {16,0,0,0,0,0,0,0}, (const void *)(gm_ci99o9vi17o), {13,0,0,0,0,0,0,0}, (const void *)(gm_ctml5u5v0b6), {12,0,0,0,0,0,0,0}, (const void *)(gm_c37hraegscf), {13,0,0,0,0,0,0,0}, (const void *)(gm_cg6k9801bth), {17,0,0,0,0,0,0,0}, (const void *)(gm_c1rsu383oii), {9,0,0,0,0,0,0,0}, (const void *)(gm_c0dnc7rtvkn), {10,0,0,0,0,0,0,0}, (const void *)(gm_cvkvo4pf3ao), {13,0,0,0,0,0,0,0}, (const void *)(gm_cr5bmkir673), {11,0,0,0,0,0,0,0}, (const void *)(gm_cf2tvhrkb4i), {10,0,0,0,0,0,0,0}, (const void *)(gm_cvdbi5naqlc), {10,0,0,0,0,0,0,0}, (const void *)(gm_crkhkm5gl4u), {9,0,0,0,0,0,0,0}, (const void *)(gm_cqj3h32qp55), {12,0,0,0,0,0,0,0}, (const void *)(gm_culmm9b6f77), {5,0,0,0,0,0,0,0}, (const void *)(gm_cohno7l1i38), {6,0,0,0,0,0,0,0}, (const void *)(gm_cseahj13him), {13,0,0,0,0,0,0,0}, (const void *)(gm_cu7p6hcki3r), {12,0,0,0,0,0,0,0}, (const void *)(gm_co8qcs2tfgl), {11,0,0,0,0,0,0,0}, (const void *)(gm_cktlopdqk3m), {9,0,0,0,0,0,0,0}, (const void *)(gm_c0ls87ilbuf), {11,0,0,0,0,0,0,0}, (const void *)(gm_c25t684jqmn), {9,0,0,0,0,0,0,0}, (const void *)(gm_c6u3v68ndhj), {15,0,0,0,0,0,0,0}, (const void *)(gm_cnamebndh0u), {17,0,0,0,0,0,0,0}, (const void *)(gm_crp82p23r50), {10,0,0,0,0,0,0,0}, (const void *)(gm_c3qn6vjgett), {16,0,0,0,0,0,0,0}, (const void *)(gm_cg8anee4p8m), {12,0,0,0,0,0,0,0}, (const void *)(gm_cst7v2er9ak), {15,0,0,0,0,0,0,0}, (const void *)(gm_cmlqnhes742), {11,0,0,0,0,0,0,0}, (const void *)(gm_ci2bhfu4ubs), {11,0,0,0,0,0,0,0}, (const void *)(gm_c3f9r0dc30f), {10,0,0,0,0,0,0,0}, (const void *)(gm_cekcekjs3gd), {10,0,0,0,0,0,0,0}, (const void *)(gm_cluuni5so2r), {12,0,0,0,0,0,0,0}, (const void *)(gm_ch7oo2qq0ut), {9,0,0,0,0,0,0,0}, (const void *)(gm_c8tjo77lsae), {14,0,0,0,0,0,0,0}, (const void *)(gm_c42hi35gano), {10,0,0,0,0,0,0,0}, (const void *)(gm_cn6gd449atc), {11,0,0,0,0,0,0,0}, (const void *)(gm_cnsmbqmon0s), {13,0,0,0,0,0,0,0}, (const void *)(gm_ccaqojd6mu3), {11,0,0,0,0,0,0,0}, (const void *)(gm_c4sfno1abeu), {12,0,0,0,0,0,0,0}, (const void *)(gm_c492nfh1fs8), {10,0,0,0,0,0,0,0}, (const void *)(gm_cmi8s8ebrne), {15,0,0,0,0,0,0,0}, (const void *)(gm_c7hqd62uf06), {12,0,0,0,0,0,0,0}, (const void *)(gm_ceguol74t45), {14,0,0,0,0,0,0,0}, (const void *)(gm_cirsidicnv5), {13,0,0,0,0,0,0,0}, (const void *)(gm_cu2h5lu905q), {10,0,0,0,0,0,0,0}, (const void *)(gm_cin6h1l3go3), {13,0,0,0,0,0,0,0}, (const void *)(gm_ci7ttfv93n2), {7,0,0,0,0,0,0,0}, (const void *)(gm_c15uorog55b), {10,0,0,0,0,0,0,0}, (const void *)(gm_ci00ppa1bel), {12,0,0,0,0,0,0,0}, (const void *)(gm_ck9verl6deo), {15,0,0,0,0,0,0,0}, (const void *)(gm_clm5mvufmk9), {13,0,0,0,0,0,0,0}, (const void *)(gm_ctv7m0ne433), {13,0,0,0,0,0,0,0}, (const void *)(gm_c9johhk66ek), {10,0,0,0,0,0,0,0}, (const void *)(gm_c27b405dr89), {13,0,0,0,0,0,0,0}, (const void *)(gm_clvdqps7o3b), {12,0,0,0,0,0,0,0}, (const void *)(gm_cr9jqogaqm3), {7,0,0,0,0,0,0,0}, (const void *)(gm_cn6da03bs2o), {13,0,0,0,0,0,0,0}, (const void *)(gm_cb1b2stq2t5), {14,0,0,0,0,0,0,0}, (const void *)(gm_c241cctja8s), {11,0,0,0,0,0,0,0}, (const void *)(gm_cggj86v0jcf), {12,0,0,0,0,0,0,0}, (const void *)(gm_cjdp9s2b8ke), {8,0,0,0,0,0,0,0}, (const void *)(gm_c1acbdql0t8), {8,0,0,0,0,0,0,0}, (const void *)(gm_cj7laggo1tk), {6,0,0,0,0,0,0,0}, (const void *)(gm_chqnsheihng), {10,0,0,0,0,0,0,0}, (const void *)(gm_clukgoosode), {7,0,0,0,0,0,0,0}, (const void *)(gm_cdpgsefppds), {10,0,0,0,0,0,0,0}, (const void *)(gm_cteeibe7rp7), {11,0,0,0,0,0,0,0}, (const void *)(gm_crqfm6dv4nn), {10,0,0,0,0,0,0,0}, (const void *)(gm_c2269q62thh), {12,0,0,0,0,0,0,0}, (const void *)(gm_cgol2nacsqk), {16,0,0,0,0,0,0,0}, (const void *)(gm_cfuh3bd2uhp), {15,0,0,0,0,0,0,0}, (const void *)(gm_c7ivttjsl5n), {11,0,0,0,0,0,0,0}, (const void *)(gm_crqmh0pj3nl), {15,0,0,0,0,0,0,0}, (const void *)(gm_cj0lnpin8vf), {8,0,0,0,0,0,0,0}, (const void *)(gm_c4tiuh7mk2d), {11,0,0,0,0,0,0,0}, (const void *)(gm_c3qovimlhhe), {15,0,0,0,0,0,0,0}, (const void *)(gm_c1ee2jgvme4), {13,0,0,0,0,0,0,0}, (const void *)(gm_ctl3huljb66), {14,0,0,0,0,0,0,0}, (const void *)(gm_cv7qlasnev6), {14,0,0,0,0,0,0,0}, (const void *)(gm_cefcq4de5hm), {15,0,0,0,0,0,0,0}, (const void *)(gm_casa74lusba), {13,0,0,0,0,0,0,0}, (const void *)(gm_ci68fq7nrih), {12,0,0,0,0,0,0,0}, (const void *)(gm_c9iiia32dp5), {18,0,0,0,0,0,0,0}, (const void *)(gm_cqnninjtgt8), {13,0,0,0,0,0,0,0}, (const void *)(gm_cofdnqtvb40), {18,0,0,0,0,0,0,0}, (const void *)(gm_ctq2uvkkaah), {15,0,0,0,0,0,0,0}, (const void *)(gm_cc265s94i15), {13,0,0,0,0,0,0,0}, (const void *)(gm_cnc4i9it772), {18,0,0,0,0,0,0,0}, (const void *)(gm_cg6fnvcs65l), {14,0,0,0,0,0,0,0}, (const void *)(gm_cocimneg8lt), {15,0,0,0,0,0,0,0}, (const void *)(gm_c53qrtqpd07), {8,0,0,0,0,0,0,0}, (const void *)(gm_c9pcm9jqphk), {14,0,0,0,0,0,0,0}, (const void *)(gm_ckc03ktjg1c), {7,0,0,0,0,0,0,0}, (const void *)(gm_c6nkahpi8fl), {13,0,0,0,0,0,0,0}, (const void *)(gm_c5ss5fgs318), {15,0,0,0,0,0,0,0}, (const void *)(gm_cg5ec9mh47d), {14,0,0,0,0,0,0,0}, (const void *)(gm_c4vhchl556o), {8,0,0,0,0,0,0,0}, (const void *)(gm_cq0g9g7b87f), {9,0,0,0,0,0,0,0}, (const void *)(gm_cpo19l5l730), {13,0,0,0,0,0,0,0}, (const void *)(gm_caifttnthfr), {12,0,0,0,0,0,0,0}, (const void *)(gm_csl6nbh2hh1), {17,0,0,0,0,0,0,0}, (const void *)(gm_cpo36c5k6u3), {10,0,0,0,0,0,0,0}, (const void *)(gm_cr79bbiln50), {10,0,0,0,0,0,0,0}, (const void *)(gm_chbnvalqv2a), {10,0,0,0,0,0,0,0}, (const void *)(gm_cm0erh7ivkm), {9,0,0,0,0,0,0,0}, (const void *)(gm_cf4vtl8gkem), {12,0,0,0,0,0,0,0}, (const void *)(gm_c5d1il4hm71), {11,0,0,0,0,0,0,0}, (const void *)(gm_cqo01p5btci), {9,0,0,0,0,0,0,0}, (const void *)(gm_cm2vo5683ud), {14,0,0,0,0,0,0,0}, (const void *)(gm_cm46qg9drac), {14,0,0,0,0,0,0,0}, (const void *)(gm_ceu6l3kq8nd), {8,0,0,0,0,0,0,0}, (const void *)(gm_cbq5t0gc1dc), {17,0,0,0,0,0,0,0}, (const void *)(gm_ctk1079vprs), {17,0,0,0,0,0,0,0}, (const void *)(gm_c5gng4s095i), {13,0,0,0,0,0,0,0}, (const void *)(gm_c48j8grr4q9), {15,0,0,0,0,0,0,0}, (const void *)(gm_crfg5jsqrn8), {11,0,0,0,0,0,0,0}, (const void *)(gm_cstj5oe66l1), {15,0,0,0,0,0,0,0}, (const void *)(gm_ct770702kot), {9,0,0,0,0,0,0,0}, (const void *)(gm_c2djfjtl5jc), {11,0,0,0,0,0,0,0}, (const void *)(gm_c5f8b5uebou), {14,0,0,0,0,0,0,0}, (const void *)(gm_c2lb3kk6lqo), {16,0,0,0,0,0,0,0}, (const void *)(gm_clvno23ud9b), {10,0,0,0,0,0,0,0}, (const void *)(gm_c0fud42m96a), {14,0,0,0,0,0,0,0}, (const void *)(gm_c88n5pv1fet), {10,0,0,0,0,0,0,0}, (const void *)(gm_c9fm3i11c4h), {15,0,0,0,0,0,0,0}, (const void *)(gm_c0csrvqf684), {12,0,0,0,0,0,0,0}, (const void *)(gm_cl4vq2cmg3n), {16,0,0,0,0,0,0,0}, (const void *)(gm_cdl9cejs0rn), {12,0,0,0,0,0,0,0}, (const void *)(gm_cj9r9fkdnql), {10,0,0,0,0,0,0,0}, (const void *)(gm_c197846e6os), {14,0,0,0,0,0,0,0}, (const void *)(gm_cno2s0kkpde), {18,0,0,0,0,0,0,0}, (const void *)(gm_ck4g4c2hdsa), {10,0,0,0,0,0,0,0}, (const void *)(gm_cnvjls9d7bs), {13,0,0,0,0,0,0,0}, (const void *)(gm_c3nd43chafr), {10,0,0,0,0,0,0,0}, (const void *)(gm_cra8v4fl851), {14,0,0,0,0,0,0,0}, (const void *)(gm_cj1udbejkfl), {11,0,0,0,0,0,0,0}, (const void *)(gm_cttkt452id7), {8,0,0,0,0,0,0,0}, (const void *)(gm_coc0hr9geeu), {13,0,0,0,0,0,0,0}, (const void *)(gm_cv89o545o3t), {13,0,0,0,0,0,0,0}, (const void *)(gm_cnp9jkm5cj5), {9,0,0,0,0,0,0,0}, (const void *)(gm_clma2v59acp), {10,0,0,0,0,0,0,0}, (const void *)(gm_c7h6rk2na3p), {11,0,0,0,0,0,0,0}, (const void *)(gm_ca51k21t9rf), {12,0,0,0,0,0,0,0}, (const void *)(gm_co2ebah0n26), {10,0,0,0,0,0,0,0}, (const void *)(gm_cgmg6s6oruj), {9,0,0,0,0,0,0,0}, (const void *)(gm_c6r7ohrn28c), {10,0,0,0,0,0,0,0}, (const void *)(gm_cavffrutlg5), {9,0,0,0,0,0,0,0}, (const void *)(gm_cdl3fbltda1), {8,0,0,0,0,0,0,0}, (const void *)(gm_c68ho62j6bo), {13,0,0,0,0,0,0,0}, (const void *)(gm_c3mcmu6d619), {12,0,0,0,0,0,0,0}, (const void *)(gm_c20odh0sdt2), {15,0,0,0,0,0,0,0}, (const void *)(gm_c6uns2odhuj), {13,0,0,0,0,0,0,0}, (const void *)(gm_ccddt1g7sm4), {7,0,0,0,0,0,0,0}, (const void *)(gm_cu438dpvro3), {6,0,0,0,0,0,0,0}, (const void *)(gm_cn4ndrap0bi), {10,0,0,0,0,0,0,0}, (const void *)(gm_cv6seq4qkcj), {11,0,0,0,0,0,0,0}, (const void *)(gm_cv5uapv4pvd), {11,0,0,0,0,0,0,0}, (const void *)(gm_cvjja6hm2dq), {8,0,0,0,0,0,0,0}, (const void *)(gm_c2frtd0b8r5), {7,0,0,0,0,0,0,0}, (const void *)(gm_c2freibtk3b), {8,0,0,0,0,0,0,0}, (const void *)(gm_cp8j3f4vfok), {17,0,0,0,0,0,0,0}, (const void *)(gm_cb84gtrvgt0), {11,0,0,0,0,0,0,0}, (const void *)(gm_cd51936obu3), {12,0,0,0,0,0,0,0}, (const void *)(gm_cb5c36ghdu6), {12,0,0,0,0,0,0,0}, (const void *)(gm_cip5k6jgpv8), {14,0,0,0,0,0,0,0}, (const void *)(gm_cp59ff0uslb), {12,0,0,0,0,0,0,0}, (const void *)(gm_c27bjdl5csp), {8,0,0,0,0,0,0,0}, (const void *)(gm_cd9e038sdui), {12,0,0,0,0,0,0,0}, (const void *)(gm_c4e7a6l6ps8), {8,0,0,0,0,0,0,0}, (const void *)(gm_clrg49sa5in), {13,0,0,0,0,0,0,0}, (const void *)(gm_ce9f2pjjje5), {12,0,0,0,0,0,0,0}, (const void *)(gm_codo993hiud), {14,0,0,0,0,0,0,0}, (const void *)(gm_cak5arv7glo), {12,0,0,0,0,0,0,0}, (const void *)(gm_coe20srv9mq), {11,0,0,0,0,0,0,0}, (const void *)(gm_c9fqc2bf42n), {13,0,0,0,0,0,0,0}, (const void *)(gm_cniepoj9ig5), {17,0,0,0,0,0,0,0}, (const void *)(gm_cc771kqodrp), {11,0,0,0,0,0,0,0}, (const void *)(gm_csjrab7nv2g), {11,0,0,0,0,0,0,0}, (const void *)(gm_cf5963erfuv), {11,0,0,0,0,0,0,0}, (const void *)(gm_c68mc5mhvi1), {19,0,0,0,0,0,0,0}, (const void *)(gm_c6e1e5f7q12), {15,0,0,0,0,0,0,0}, (const void *)(gm_ch22e08kfdr), {13,0,0,0,0,0,0,0}, (const void *)(gm_c2r9gra7lio), {7,0,0,0,0,0,0,0}, (const void *)(gm_cvqtuookrqu), {15,0,0,0,0,0,0,0}, (const void *)(gm_cu81pnktdq7), {6,0,0,0,0,0,0,0}, (const void *)(gm_cvqpvclet3c), {12,0,0,0,0,0,0,0}, (const void *)(gm_ci17v7eu7ie), {19,0,0,0,0,0,0,0}, (const void *)(gm_c4l5s5incp0), {19,0,0,0,0,0,0,0}, (const void *)(gm_c11so8ltoji), {14,0,0,0,0,0,0,0}, (const void *)(gm_culvm9nfc5b), {7,0,0,0,0,0,0,0}, (const void *)(gm_cqh4699ohp1), {12,0,0,0,0,0,0,0}, (const void *)(gm_cekmcinv8vj), {7,0,0,0,0,0,0,0}, (const void *)(gm_ccc6k799hit), {15,0,0,0,0,0,0,0}, (const void *)(gm_csf4qrhmdni), {11,0,0,0,0,0,0,0}, (const void *)(gm_cbcvgdu9hqq), {13,0,0,0,0,0,0,0}, (const void *)(gm_cdgsmpuieso), {9,0,0,0,0,0,0,0}, (const void *)(gm_csvra0rbkqr), {14,0,0,0,0,0,0,0}, (const void *)(gm_c1e56h5qre5), {7,0,0,0,0,0,0,0}, (const void *)(gm_c8s084ng4de), {16,0,0,0,0,0,0,0}, (const void *)(gm_cqnivl03sg1), {11,0,0,0,0,0,0,0}, (const void *)(gm_cmguq17b7s7), {12,0,0,0,0,0,0,0}, (const void *)(gm_cmmekm3sumt), {14,0,0,0,0,0,0,0}, (const void *)(gm_cjul3bcvdmj), {11,0,0,0,0,0,0,0}, (const void *)(gm_chood7kcjcb), {12,0,0,0,0,0,0,0}, (const void *)(gm_c0rg58erk6j), {16,0,0,0,0,0,0,0}, (const void *)(gm_crgteoiqj1o), {16,0,0,0,0,0,0,0}, (const void *)(gm_clg75lk6drj), {12,0,0,0,0,0,0,0}, (const void *)(gm_cfi8d9kslon), {16,0,0,0,0,0,0,0}, (const void *)(gm_cvd9iibndoh), {13,0,0,0,0,0,0,0}, (const void *)(gm_c0q53fhssj2), {16,0,0,0,0,0,0,0}, (const void *)(gm_c8jm3cic2p2), {8,0,0,0,0,0,0,0}, (const void *)(gm_cak7ipm5057), {14,0,0,0,0,0,0,0}, (const void *)(gm_c6t56m8l89c), {12,0,0,0,0,0,0,0}, (const void *)(gm_cp1ml2gmkqk), {10,0,0,0,0,0,0,0}, (const void *)(gm_c8072e25pav), {10,0,0,0,0,0,0,0}, (const void *)(gm_ccjrv67icbu), {9,0,0,0,0,0,0,0}, (const void *)(gm_cksjfqi5g5s), {6,0,0,0,0,0,0,0}, (const void *)(gm_c7eioqmqiu6), {15,0,0,0,0,0,0,0}, (const void *)(gm_ce77olu46sf), {13,0,0,0,0,0,0,0}, (const void *)(gm_cvs6vo5jdf4), {10,0,0,0,0,0,0,0}, (const void *)(gm_cmj4bf044v6), {10,0,0,0,0,0,0,0}, (const void *)(gm_cotqdal1bh8), {14,0,0,0,0,0,0,0}, (const void *)(gm_cce3ngkp902), {17,0,0,0,0,0,0,0}, (const void *)(gm_c9jnpk2uevr), {10,0,0,0,0,0,0,0}, (const void *)(gm_cbablqr5s1c), {13,0,0,0,0,0,0,0}, (const void *)(gm_cs6bk95fvm6), {9,0,0,0,0,0,0,0}, (const void *)(gm_co12fctq0tb), {12,0,0,0,0,0,0,0}, (const void *)(gm_crvu2shlnv1), {13,0,0,0,0,0,0,0}, (const void *)(gm_cel26emnef3), {20,0,0,0,0,0,0,0}, (const void *)(gm_c2ipgotikt6), {11,0,0,0,0,0,0,0}, (const void *)(gm_c37ep5ut79f), {18,0,0,0,0,0,0,0}, (const void *)(gm_csfneisrro6), {21,0,0,0,0,0,0,0}, (const void *)(gm_ca55ovqslsj), {18,0,0,0,0,0,0,0}, (const void *)(gm_c48gr1ojkqv), {17,0,0,0,0,0,0,0}, (const void *)(gm_cr7t18acp76), {17,0,0,0,0,0,0,0}, (const void *)(gm_cqetdm4f2br), {23,0,0,0,0,0,0,0}, (const void *)(gm_cr3fvch8d5h), {24,0,0,0,0,0,0,0}, (const void *)(gm_c9238tf84vk), {22,0,0,0,0,0,0,0}, (const void *)(gm_co12tk7qq1v), {22,0,0,0,0,0,0,0}, (const void *)(gm_c9p0tmanf44), {23,0,0,0,0,0,0,0}, (const void *)(gm_cici33oq4ej), {20,0,0,0,0,0,0,0}, (const void *)(gm_ckmag0qa3u4), {24,0,0,0,0,0,0,0}, (const void *)(gm_c05dq01rane), {23,0,0,0,0,0,0,0}, (const void *)(gm_cm5uv3u8od5), {16,0,0,0,0,0,0,0}, (const void *)(gm_cmjb7q9k4q2), {16,0,0,0,0,0,0,0}, (const void *)(gm_co8acrorhd4), {15,0,0,0,0,0,0,0}, (const void *)(gm_c9lbkjk02t8), {17,0,0,0,0,0,0,0}, (const void *)(gm_c77kjqc655v), {13,0,0,0,0,0,0,0}, (const void *)(gm_chtudgm173t), {18,0,0,0,0,0,0,0}, (const void *)(gm_cbi5mkirf80), {13,0,0,0,0,0,0,0}, (const void *)(gm_c594frs1v47), {15,0,0,0,0,0,0,0}, (const void *)(gm_coo5ah4mgut), {17,0,0,0,0,0,0,0}, (const void *)(gm_c3id6r2coqv), {20,0,0,0,0,0,0,0}, (const void *)(gm_cbf2ih7acs5), {20,0,0,0,0,0,0,0}, (const void *)(gm_cdcnhdo9vq1), {21,0,0,0,0,0,0,0}, (const void *)(gm_cngesac9cku), {20,0,0,0,0,0,0,0}, (const void *)(gm_cvgtb0olmrl), {22,0,0,0,0,0,0,0}, (const void *)(gm_c3lnnelfs1b), {21,0,0,0,0,0,0,0}, (const void *)(gm_c31unevet2f), {21,0,0,0,0,0,0,0}, (const void *)(gm_cvsg3cknu58), {20,0,0,0,0,0,0,0}, (const void *)(gm_cdthdal4qv0), {15,0,0,0,0,0,0,0}, (const void *)(gm_cl2418bpicq), {18,0,0,0,0,0,0,0}, (const void *)(gm_cidchnt428c), {16,0,0,0,0,0,0,0}, (const void *)(gm_chaj72g8c5s), {17,0,0,0,0,0,0,0}, (const void *)(gm_c1slqts3bs5), {15,0,0,0,0,0,0,0}, (const void *)(gm_cldj6nf33o6), {23,0,0,0,0,0,0,0}, (const void *)(gm_c2c24nq4bio), {15,0,0,0,0,0,0,0}, (const void *)(gm_curl1hml7rm), {14,0,0,0,0,0,0,0}, (const void *)(gm_ctrbvuj0v5h), {17,0,0,0,0,0,0,0}, (const void *)(gm_cr19rp2pu2o), {17,0,0,0,0,0,0,0}, (const void *)(gm_ctd04q6g9fu), {16,0,0,0,0,0,0,0}, (const void *)(gm_c0pc16otld5), {16,0,0,0,0,0,0,0}, (const void *)(gm_cuccpjtg72g), {17,0,0,0,0,0,0,0}, (const void *)(gm_cgnordttsce), {18,0,0,0,0,0,0,0}, (const void *)(gm_cdpvll58o05), {13,0,0,0,0,0,0,0}, (const void *)(gm_c4e0dkfb786), {13,0,0,0,0,0,0,0}, (const void *)(gm_cgfs9o831rl), {14,0,0,0,0,0,0,0}, (const void *)(gm_ccvq6ak5vqt), {21,0,0,0,0,0,0,0}, (const void *)(gm_caq0k4c91mi), {18,0,0,0,0,0,0,0}, (const void *)(gm_ce2q07fhme9), {17,0,0,0,0,0,0,0}, (const void *)(gm_cq2rjg8bcgf), {15,0,0,0,0,0,0,0}, (const void *)(gm_cnu26n7o35k), {16,0,0,0,0,0,0,0}, (const void *)(gm_ckflgpabal2), {17,0,0,0,0,0,0,0}, (const void *)(gm_cfk8q0p4akd), {15,0,0,0,0,0,0,0}, (const void *)(gm_cd3dapj0eq6), {18,0,0,0,0,0,0,0}, (const void *)(gm_cd3fq2rn5pa), {16,0,0,0,0,0,0,0}, (const void *)(gm_cb0luo4jte5), {18,0,0,0,0,0,0,0}, (const void *)(gm_ct08ni3bht0), {16,0,0,0,0,0,0,0}, (const void *)(gm_cc69mnah8ql), {20,0,0,0,0,0,0,0}, (const void *)(gm_crqv76p87h5), {15,0,0,0,0,0,0,0}, (const void *)(gm_cv6va86o2h7), {17,0,0,0,0,0,0,0}, (const void *)(gm_c1kkbl7a93h), {22,0,0,0,0,0,0,0}, (const void *)(gm_cj76dagv726), {20,0,0,0,0,0,0,0}, (const void *)(gm_cpnd3779jd1), {17,0,0,0,0,0,0,0}, (const void *)(gm_cjn30rfvho1), {12,0,0,0,0,0,0,0}, (const void *)(gm_cmhd2ru7hv5), {16,0,0,0,0,0,0,0}, (const void *)(gm_cc1tlbeodau), {18,0,0,0,0,0,0,0}, (const void *)(gm_caqh9thokkk), {24,0,0,0,0,0,0,0}, (const void *)(gm_c695ht3i3k5), {14,0,0,0,0,0,0,0}, (const void *)(gm_crej2ohjnm6), {17,0,0,0,0,0,0,0}, (const void *)(gm_c3s0tb02lm3), {18,0,0,0,0,0,0,0}, (const void *)(gm_cl1tr3o4lht), {17,0,0,0,0,0,0,0}, (const void *)(gm_cojsnepuc9r), {17,0,0,0,0,0,0,0}, (const void *)(gm_cmvt5u3sd4u), {21,0,0,0,0,0,0,0}, (const void *)(gm_c8bfg2d11o2), {22,0,0,0,0,0,0,0}, (const void *)(gm_ccvscor2u0k), {18,0,0,0,0,0,0,0}, (const void *)(gm_cti8kmh5jp9), {12,0,0,0,0,0,0,0}, (const void *)(gm_cktmp0nqk24), {15,0,0,0,0,0,0,0}, (const void *)(gm_cuchprs93th), {22,0,0,0,0,0,0,0}, (const void *)(gm_csfuo2op2sa), {20,0,0,0,0,0,0,0}, (const void *)(gm_chc64a7ppp0), {18,0,0,0,0,0,0,0}, (const void *)(gm_cduitbi3610), {12,0,0,0,0,0,0,0}, (const void *)(gm_cuqnmtudt5v), {18,0,0,0,0,0,0,0}, (const void *)(gm_c6r225ceh3n), {12,0,0,0,0,0,0,0}, (const void *)(gm_cic48qb07ll), {13,0,0,0,0,0,0,0}, (const void *)(gm_co7l50u3jj8), {12,0,0,0,0,0,0,0}, (const void *)(gm_cub2e76kk44), {18,0,0,0,0,0,0,0}, (const void *)(gm_cvbmkdtloor), {16,0,0,0,0,0,0,0}, (const void *)(gm_c1imibc5054), {15,0,0,0,0,0,0,0}, (const void *)(gm_cf0ui6v3nnl), {19,0,0,0,0,0,0,0}, (const void *)(gm_ckjrvb0mn8f), {17,0,0,0,0,0,0,0}, (const void *)(gm_c0660dl2qrg), {13,0,0,0,0,0,0,0}, (const void *)(gm_c5kknk2pfl1), {10,0,0,0,0,0,0,0}, (const void *)(gm_cme16fo4ff0), {16,0,0,0,0,0,0,0}, (const void *)(gm_ctqglr1ctes), {15,0,0,0,0,0,0,0}, (const void *)(gm_c8r2duigecd), {14,0,0,0,0,0,0,0}, (const void *)(gm_ch58soc9162), {17,0,0,0,0,0,0,0}, (const void *)(gm_c8qk6i2aotp), {17,0,0,0,0,0,0,0}, (const void *)(gm_c9qosghcc88), {15,0,0,0,0,0,0,0}, (const void *)(gm_cko648ve9m7), {16,0,0,0,0,0,0,0}, (const void *)(gm_c4lko3t5ju6), {12,0,0,0,0,0,0,0}, (const void *)(gm_cki3q9005l7), {15,0,0,0,0,0,0,0}, (const void *)(gm_c26k2cmdar0), {14,0,0,0,0,0,0,0}, (const void *)(gm_cltqof9gbo3), {14,0,0,0,0,0,0,0}, (const void *)(gm_c2t4kbif91b), {12,0,0,0,0,0,0,0}, (const void *)(gm_c2qpjifv1ld), {14,0,0,0,0,0,0,0}, (const void *)(gm_cga7o6vv6ee), {15,0,0,0,0,0,0,0}, (const void *)(gm_c4foiq72jnv), {13,0,0,0,0,0,0,0}, (const void *)(gm_cmh806v11do), {11,0,0,0,0,0,0,0}, (const void *)(gm_c4qolmv12v6), {12,0,0,0,0,0,0,0}, (const void *)(gm_c2p7lrlvdi0), {15,0,0,0,0,0,0,0}, (const void *)(gm_csrbo0nidah), {15,0,0,0,0,0,0,0}, (const void *)(gm_c9ir9e81b22), {16,0,0,0,0,0,0,0}, (const void *)(gm_c2m9n9gcpg3), {15,0,0,0,0,0,0,0}, (const void *)(gm_c23e1m08asv), {18,0,0,0,0,0,0,0}, (const void *)(gm_c11cruo6mud), {18,0,0,0,0,0,0,0}, (const void *)(gm_cekoi5eji44), {17,0,0,0,0,0,0,0}, (const void *)(gm_c1fcgpf1rtt), {16,0,0,0,0,0,0,0}, (const void *)(gm_cm0lj8jocl0), {15,0,0,0,0,0,0,0}, (const void *)(gm_c63ghkp9ih6), {15,0,0,0,0,0,0,0}, (const void *)(gm_cv22jstl3ts), {23,0,0,0,0,0,0,0}, (const void *)(gm_ckb6o81culo), {15,0,0,0,0,0,0,0}, (const void *)(gm_c7eacg5v6am), {16,0,0,0,0,0,0,0}, (const void *)(gm_cgu8ejs3v7e), {15,0,0,0,0,0,0,0}, (const void *)(gm_c89a5bj2oq9), {14,0,0,0,0,0,0,0}, (const void *)(gm_cu57rfimv2d), {15,0,0,0,0,0,0,0}, (const void *)(gm_c2aflp0e4uq), {12,0,0,0,0,0,0,0}, (const void *)(gm_cniil8gupl1), {19,0,0,0,0,0,0,0}, (const void *)(gm_cjh95t4uk5k), {12,0,0,0,0,0,0,0}, (const void *)(gm_cjbn9224cfj), {13,0,0,0,0,0,0,0}, (const void *)(gm_c5n7fqq657d), {12,0,0,0,0,0,0,0}, (const void *)(gm_ct7mtvph9k9), {21,0,0,0,0,0,0,0}, (const void *)(gm_c3ns59c89a9), {14,0,0,0,0,0,0,0}, (const void *)(gm_c59blfh29ob), {18,0,0,0,0,0,0,0}, (const void *)(gm_chmgsf0ktbq), {22,0,0,0,0,0,0,0}, (const void *)(gm_c34540c6a0n), {17,0,0,0,0,0,0,0}, (const void *)(gm_ci4ad5vg608), {18,0,0,0,0,0,0,0}, (const void *)(gm_c088f1pjmfm), {17,0,0,0,0,0,0,0}, (const void *)(gm_c4h781n4rpp), {19,0,0,0,0,0,0,0}, (const void *)(gm_cd3q9n6fv6s), {19,0,0,0,0,0,0,0}, (const void *)(gm_c8a5oj09f3a), {19,0,0,0,0,0,0,0}, (const void *)(gm_cajq7m8gl2m), {17,0,0,0,0,0,0,0}, (const void *)(gm_ccdoi2lmgjf), {16,0,0,0,0,0,0,0}, (const void *)(gm_ck8bo9svqss), {19,0,0,0,0,0,0,0}, (const void *)(gm_cphqntrjqsh), {17,0,0,0,0,0,0,0}, (const void *)(gm_cfb9giqa8mh), {15,0,0,0,0,0,0,0}, (const void *)(gm_cv2ltdsifg0), {13,0,0,0,0,0,0,0}, (const void *)(gm_cg842tbmph7), {18,0,0,0,0,0,0,0}, (const void *)(gm_ctdb652f9m9), {14,0,0,0,0,0,0,0}, (const void *)(gm_cgtbnn5bp9d), {20,0,0,0,0,0,0,0}, (const void *)(gm_co7a0t2ianm), {18,0,0,0,0,0,0,0}, (const void *)(gm_cvrs0oi3mqj), {16,0,0,0,0,0,0,0}, (const void *)(gm_cbnieqf5gp6), {15,0,0,0,0,0,0,0}, (const void *)(gm_ca7mh5hv8l5), {16,0,0,0,0,0,0,0}, (const void *)(gm_cbptat62j4q), {20,0,0,0,0,0,0,0}, (const void *)(gm_ccga4ogj2t8), {20,0,0,0,0,0,0,0}, (const void *)(gm_cgcjrbm1g6g), {15,0,0,0,0,0,0,0}, (const void *)(gm_ct5tfs7kccj), {12,0,0,0,0,0,0,0}, (const void *)(gm_c9954nr2v1a), {15,0,0,0,0,0,0,0}, (const void *)(gm_c70eumvf0f6), {15,0,0,0,0,0,0,0}, (const void *)(gm_c1gqp1l9f93), {17,0,0,0,0,0,0,0}, (const void *)(gm_cted46sq8io), {16,0,0,0,0,0,0,0}, (const void *)(gm_cmhi8h8pi3j), {16,0,0,0,0,0,0,0}, (const void *)(gm_ck8l81gmvfi), {16,0,0,0,0,0,0,0}, (const void *)(gm_ctifs5br4ut), {14,0,0,0,0,0,0,0}, (const void *)(gm_cabtod6rc2s), {13,0,0,0,0,0,0,0}, (const void *)(gm_ci7ltc3ee4j), {18,0,0,0,0,0,0,0}, (const void *)(gm_c8gaf7j8138), {22,0,0,0,0,0,0,0}, (const void *)(gm_cb6odgs71gd), {20,0,0,0,0,0,0,0}, (const void *)(gm_c8hio7kt7f2), {19,0,0,0,0,0,0,0}, (const void *)(gm_cc3h8j5qa96), {21,0,0,0,0,0,0,0}, (const void *)(gm_clcnshqt4f1), {20,0,0,0,0,0,0,0}, (const void *)(gm_cioj23mg93b), {12,0,0,0,0,0,0,0}, (const void *)(gm_c4bm59qba84), {23,0,0,0,0,0,0,0}, (const void *)(gm_cppfkdtecp7), {21,0,0,0,0,0,0,0}, (const void *)(gm_claji31rv9b), {20,0,0,0,0,0,0,0}, (const void *)(gm_crj95gb2abp), {24,0,0,0,0,0,0,0}, (const void *)(gm_clj0gt4t09v), {22,0,0,0,0,0,0,0}, (const void *)(gm_cbi5pp6m0f5), {21,0,0,0,0,0,0,0}, (const void *)(gm_co0lav2s4h6), {15,0,0,0,0,0,0,0}, (const void *)(gm_cbv1jva9loc), {13,0,0,0,0,0,0,0}, (const void *)(gm_coj4e44iml2), {13,0,0,0,0,0,0,0}, (const void *)(gm_cbu1tl2371s), {13,0,0,0,0,0,0,0}, (const void *)(gm_c03kvtq8f52), {13,0,0,0,0,0,0,0}, (const void *)(gm_cf7gjp3gbgb), {10,0,0,0,0,0,0,0}, (const void *)(gm_cbd75ecd4s7), {14,0,0,0,0,0,0,0}, (const void *)(gm_c0caevmrgj7), {15,0,0,0,0,0,0,0}, (const void *)(gm_c0i06lnpscs), {14,0,0,0,0,0,0,0}, (const void *)(gm_cl0hppgo82u), {15,0,0,0,0,0,0,0}, (const void *)(gm_chfkhuko9hq), {14,0,0,0,0,0,0,0}, (const void *)(gm_ctaes9lgc8o), {5,0,0,0,0,0,0,0}, (const void *)(gm_cvj7qik170q), {10,0,0,0,0,0,0,0}, (const void *)(gm_carv2m0e6dh), {15,0,0,0,0,0,0,0}, (const void *)(gm_ckuc9iov2bu), {15,0,0,0,0,0,0,0}, (const void *)(gm_cpohq06is81), {18,0,0,0,0,0,0,0}, (const void *)(gm_cf3lu5esp0u), {14,0,0,0,0,0,0,0}, (const void *)(gm_c9glveennm9), {7,0,0,0,0,0,0,0}, (const void *)(gm_c6t2sauq8nd), {11,0,0,0,0,0,0,0}, (const void *)(gm_c9ghfk0trtf), {16,0,0,0,0,0,0,0}, (const void *)(gm_cqp4offm69h), {14,0,0,0,0,0,0,0}, (const void *)(gm_c6sqv7a1g02), {11,0,0,0,0,0,0,0}, (const void *)(gm_cprvcg6klt5), {7,0,0,0,0,0,0,0}, (const void *)(gm_c0htbj7rpau), {13,0,0,0,0,0,0,0}, (const void *)(gm_cn83ooj5t83), {11,0,0,0,0,0,0,0}, (const void *)(gm_c0btph8uhrf), {16,0,0,0,0,0,0,0}, (const void *)(gm_c24q61g93qt), {11,0,0,0,0,0,0,0}, (const void *)(gm_clemmbrgdba), {11,0,0,0,0,0,0,0}, (const void *)(gm_cgkdfvdhonu), {9,0,0,0,0,0,0,0}, (const void *)(gm_c7q4r4q2tnb), {13,0,0,0,0,0,0,0}, (const void *)(gm_crs64s6ltrq), {7,0,0,0,0,0,0,0}, (const void *)(gm_clifm8v213v), {11,0,0,0,0,0,0,0}, (const void *)(gm_cjpdn70aq3a), {11,0,0,0,0,0,0,0}, (const void *)(gm_cluh5v2kndo), {13,0,0,0,0,0,0,0}, (const void *)(gm_cvbhmfcqldr), {7,0,0,0,0,0,0,0}, (const void *)(gm_cmobj7nr193), {8,0,0,0,0,0,0,0}, (const void *)(gm_cdbp9fkom39), {14,0,0,0,0,0,0,0}, (const void *)(gm_cq5ns89kq25), {17,0,0,0,0,0,0,0}, (const void *)(gm_c6jvl3vmif9), {12,0,0,0,0,0,0,0}, (const void *)(gm_ceg13fmd9p5), {9,0,0,0,0,0,0,0}, (const void *)(gm_cs1a6hpb4tl), {9,0,0,0,0,0,0,0}, (const void *)(gm_ccmh5m35p12), {12,0,0,0,0,0,0,0}, (const void *)(gm_cf54sk0hptm), {14,0,0,0,0,0,0,0}, (const void *)(gm_c04t6omvfot), {8,0,0,0,0,0,0,0}, (const void *)(gm_cdrae7psjg7), {11,0,0,0,0,0,0,0}, (const void *)(gm_ca0akrifg58), {14,0,0,0,0,0,0,0}, (const void *)(gm_c9a271do7fs), {11,0,0,0,0,0,0,0}, (const void *)(gm_clhun18l9s1), {12,0,0,0,0,0,0,0}, (const void *)(gm_cq4c6lulbr0), {8,0,0,0,0,0,0,0}, (const void *)(gm_c1rlc5orstl), {12,0,0,0,0,0,0,0}, (const void *)(gm_co300n22dhd), {12,0,0,0,0,0,0,0}, (const void *)(gm_chrlrh6k1o9), {13,0,0,0,0,0,0,0}, (const void *)(gm_c100tmpvofg), {12,0,0,0,0,0,0,0}, (const void *)(gm_cg0qc0a3nbc), {13,0,0,0,0,0,0,0}, (const void *)(gm_c3bao16nud9), {9,0,0,0,0,0,0,0}, (const void *)(gm_cmt4hs1n9pv), {16,0,0,0,0,0,0,0}, (const void *)(gm_c5hre2j9ibr), {14,0,0,0,0,0,0,0}, (const void *)(gm_c5luqso7mfs), {14,0,0,0,0,0,0,0}, (const void *)(gm_cug972br2ci), {15,0,0,0,0,0,0,0}, (const void *)(gm_c1mmp904pgt), {15,0,0,0,0,0,0,0}, (const void *)(gm_cpoc1jm9jhi), {21,0,0,0,0,0,0,0}, (const void *)(gm_cv5hr3rc9ia), {14,0,0,0,0,0,0,0}, (const void *)(gm_c6a30ikp8fo), {15,0,0,0,0,0,0,0}, (const void *)(gm_cb5fv0thuuc), {10,0,0,0,0,0,0,0}, (const void *)(gm_cm5m7feu2p0), {7,0,0,0,0,0,0,0}, (const void *)(gm_c7fv6lh2vg3), {13,0,0,0,0,0,0,0}, (const void *)(gm_c4ano5rc7vg), {7,0,0,0,0,0,0,0}, (const void *)(gm_cuoub42m7hr), {13,0,0,0,0,0,0,0}, (const void *)(gm_ct02tar5td6), {17,0,0,0,0,0,0,0}, (const void *)(gm_cjstjqqs297), {13,0,0,0,0,0,0,0}, (const void *)(gm_crpjetb3i6v), {13,0,0,0,0,0,0,0}, (const void *)(gm_cp085rd6mcr), {18,0,0,0,0,0,0,0}, (const void *)(gm_cmrktuq9fk8), {11,0,0,0,0,0,0,0}, (const void *)(gm_cba40t6v371), {13,0,0,0,0,0,0,0}, (const void *)(gm_cgos6lji9bu), {13,0,0,0,0,0,0,0}, (const void *)(gm_cgiigsh8vkh), {14,0,0,0,0,0,0,0}, (const void *)(gm_cb6b4o0ehfr), {7,0,0,0,0,0,0,0}, (const void *)(gm_c38ik6g56l1), {11,0,0,0,0,0,0,0}, (const void *)(gm_cu7p5pekdh7), {10,0,0,0,0,0,0,0}, (const void *)(gm_csdhlae5kjl), {7,0,0,0,0,0,0,0}, (const void *)(gm_c4acu09247h), {6,0,0,0,0,0,0,0}, (const void *)(gm_csrjh9b8l26), {9,0,0,0,0,0,0,0}, (const void *)(gm_c1ij4q8blj5), {11,0,0,0,0,0,0,0}, (const void *)(gm_c4eteliahlv), {14,0,0,0,0,0,0,0}, (const void *)(gm_cjh1pb84eq6), {10,0,0,0,0,0,0,0}, (const void *)(gm_cbt7lbehtvt), {6,0,0,0,0,0,0,0}, (const void *)(gm_c50adde393h), {14,0,0,0,0,0,0,0}, (const void *)(gm_c9gkcakrq1i), {11,0,0,0,0,0,0,0}, (const void *)(gm_c3av1quak3f), {11,0,0,0,0,0,0,0}, (const void *)(gm_cflqo61nhfn), {11,0,0,0,0,0,0,0}, (const void *)(gm_cmgcaocfubk), {13,0,0,0,0,0,0,0}, (const void *)(gm_ckit8mba9h3), {13,0,0,0,0,0,0,0}, (const void *)(gm_c480929q330), {19,0,0,0,0,0,0,0}, (const void *)(gm_cksroj8n6f5), {14,0,0,0,0,0,0,0}, (const void *)(gm_cqp6nkhovef), {16,0,0,0,0,0,0,0}, (const void *)(gm_cann553t369), {12,0,0,0,0,0,0,0}, (const void *)(gm_cm8f8u8bf82), {17,0,0,0,0,0,0,0}, (const void *)(gm_cpooulh247t), {15,0,0,0,0,0,0,0}, (const void *)(gm_cqceltuddm0), {14,0,0,0,0,0,0,0}, (const void *)(gm_cj995feuhv1), {7,0,0,0,0,0,0,0}, (const void *)(gm_c67l2omvcu8), {7,0,0,0,0,0,0,0}, (const void *)(gm_c2f7k3os038), {14,0,0,0,0,0,0,0}, (const void *)(gm_cm4a27v05go), {10,0,0,0,0,0,0,0}, (const void *)(gm_c65kr1rsgn9), {7,0,0,0,0,0,0,0}, (const void *)(gm_cufc6qc1etv), {14,0,0,0,0,0,0,0}, (const void *)(gm_cq11i14n72r), {11,0,0,0,0,0,0,0}, (const void *)(gm_cvkojo8s6ba), {17,0,0,0,0,0,0,0}, (const void *)(gm_cslqsna8854), {10,0,0,0,0,0,0,0}, (const void *)(gm_ce8njs30j3v), {12,0,0,0,0,0,0,0}, (const void *)(gm_cdm82qt9q4k), {12,0,0,0,0,0,0,0}, (const void *)(gm_com2sfco4sn), {10,0,0,0,0,0,0,0}, (const void *)(gm_c0v1mamm3tr), {10,0,0,0,0,0,0,0}, (const void *)(gm_cm9gvq5uria), {7,0,0,0,0,0,0,0}, (const void *)(gm_c8jnk1j66q0), {18,0,0,0,0,0,0,0}, (const void *)(gm_cc0nqs7g9n0), {20,0,0,0,0,0,0,0}, (const void *)(gm_cgvgpan28ho), {14,0,0,0,0,0,0,0}, (const void *)(gm_c4jpk3oa4uu), {13,0,0,0,0,0,0,0}, (const void *)(gm_codi43tk0bv), {15,0,0,0,0,0,0,0}, (const void *)(gm_cbrv3dl2a81), {15,0,0,0,0,0,0,0}, (const void *)(gm_cn8n2qm0ajc), {17,0,0,0,0,0,0,0}, (const void *)(gm_cj7nahkq5l2), {12,0,0,0,0,0,0,0}, (const void *)(gm_cn5plcn8cor), {18,0,0,0,0,0,0,0}, (const void *)(gm_ct8bc202pk9), {17,0,0,0,0,0,0,0}, (const void *)(gm_cfr7n5gii13), {15,0,0,0,0,0,0,0}, (const void *)(gm_c0bh2hq2q1t), {18,0,0,0,0,0,0,0}, (const void *)(gm_c5a23j3tfa3), {12,0,0,0,0,0,0,0}, (const void *)(gm_csoo46ni5as), {14,0,0,0,0,0,0,0}, (const void *)(gm_ckhre4rk0rs), {11,0,0,0,0,0,0,0}, (const void *)(gm_cb8hqfgtfat), {14,0,0,0,0,0,0,0}, (const void *)(gm_cdom2bacick), {16,0,0,0,0,0,0,0}, (const void *)(gm_c90i44v9v1f), {13,0,0,0,0,0,0,0}, (const void *)(gm_cr7kc7h0bec), {15,0,0,0,0,0,0,0}, (const void *)(gm_cjnllnc298p), {14,0,0,0,0,0,0,0}, (const void *)(gm_c95prt5qpss), {12,0,0,0,0,0,0,0}, (const void *)(gm_clhfr55otb3), {18,0,0,0,0,0,0,0}, (const void *)(gm_cb17gan042q), {14,0,0,0,0,0,0,0}}};
const gm_cphj36bitbq_t gm_cphj36bitbq[1] __attribute__((aligned(8))) = {{(const void *)(gm_cdmg1tph9ts), {4,0,0,0,0,0,0,0}, (const void *)(gm_c9smt58mcql), {5,0,0,0,0,0,0,0}, (const void *)(gm_c1m49utf476), {4,0,0,0,0,0,0,0}, (const void *)(gm_cq9lk6ce28a), {4,0,0,0,0,0,0,0}, (const void *)(gm_csoii12j71c), {5,0,0,0,0,0,0,0}, (const void *)(gm_chsnc6dou61), {8,0,0,0,0,0,0,0}, (const void *)(gm_cg0jqpbrhpd), {7,0,0,0,0,0,0,0}, (const void *)(gm_cq8smm747r5), {2,0,0,0,0,0,0,0}, (const void *)(gm_cs3r3u3eelc), {6,0,0,0,0,0,0,0}, (const void *)(gm_cpi9n8ms3ie), {4,0,0,0,0,0,0,0}, (const void *)(gm_c82i6abqvvu), {4,0,0,0,0,0,0,0}, (const void *)(gm_cmdcrpgn3bo), {6,0,0,0,0,0,0,0}, (const void *)(gm_cftil4g103c), {5,0,0,0,0,0,0,0}, (const void *)(gm_c653lc0efgo), {3,0,0,0,0,0,0,0}, (const void *)(gm_cenbs8unhg6), {4,0,0,0,0,0,0,0}, (const void *)(gm_coeovpdckud), {2,0,0,0,0,0,0,0}, (const void *)(gm_ci5i3g6ghat), {6,0,0,0,0,0,0,0}, (const void *)(gm_c7k2o7e3uv7), {3,0,0,0,0,0,0,0}, (const void *)(gm_c43le3enhbn), {4,0,0,0,0,0,0,0}, (const void *)(gm_ch037afqg9e), {8,0,0,0,0,0,0,0}, (const void *)(gm_c4b4noc2csc), {8,0,0,0,0,0,0,0}, (const void *)(gm_cbg49j387l1), {6,0,0,0,0,0,0,0}, (const void *)(gm_c9n447mn3q9), {5,0,0,0,0,0,0,0}, (const void *)(gm_c19scujv4gq), {6,0,0,0,0,0,0,0}, (const void *)(gm_ctrudjfeksb), {6,0,0,0,0,0,0,0}, (const void *)(gm_ck5m2h3unvq), {6,0,0,0,0,0,0,0}, (const void *)(gm_ccliptj8gld), {6,0,0,0,0,0,0,0}, (const void *)(gm_c51kem98eiq), {6,0,0,0,0,0,0,0}, (const void *)(gm_cu04o97732p), {7,0,0,0,0,0,0,0}, (const void *)(gm_ccq673m4u5l), {5,0,0,0,0,0,0,0}, (const void *)(gm_c97f5362n6p), {8,0,0,0,0,0,0,0}, (const void *)(gm_cdeh13viquh), {4,0,0,0,0,0,0,0}, (const void *)(gm_cc5iio3s0t7), {8,0,0,0,0,0,0,0}, (const void *)(gm_cr8vi7458l3), {5,0,0,0,0,0,0,0}, (const void *)(gm_cs5feb7nj6r), {3,0,0,0,0,0,0,0}, (const void *)(gm_c9vs9vsb4ar), {6,0,0,0,0,0,0,0}, (const void *)(gm_cd08h1gi9e5), {7,0,0,0,0,0,0,0}, (const void *)(gm_cesm14gq4bu), {7,0,0,0,0,0,0,0}, (const void *)(gm_c8nfq84m99e), {8,0,0,0,0,0,0,0}, (const void *)(gm_ccb8g03q3co), {13,0,0,0,0,0,0,0}, (const void *)(gm_cas4sbdf6ub), {12,0,0,0,0,0,0,0}, (const void *)(gm_c4f2cgckmo6), {7,0,0,0,0,0,0,0}, (const void *)(gm_cp10508qfq2), {9,0,0,0,0,0,0,0}}};
const gm_ctdm11uuaj6_t gm_ctdm11uuaj6[1] __attribute__((aligned(8))) = {{(const void *)(gm_cift5pqfpf8), {5,0,0,0,0,0,0,0}}};
const gm_k11oab1ggqf_t gm_k11oab1ggqf[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb4m5qm2daehm), {21,0,0,0,0,0,0,0,34,2,0,0,39,0,0,0}, (const void *)(gm_sqvb27hiolbh8), {10,0,0,0,0,0,0,0}}};
const gm_k3fi6v0k8sr_t gm_k3fi6v0k8sr[1] __attribute__((aligned(8))) = {{(const void *)(gm_s2u46tincrqmv), {24,0,0,0,0,0,0,0,53,0,0,0,16,0,0,0}, (const void *)(gm_s797e8kr2a9qh), {13,0,0,0,0,0,0,0}}};
const gm_k3id17vjpra_t gm_k3id17vjpra[1] __attribute__((aligned(8))) = {{(const void *)(gm_svksed7nkdegg), {24,0,0,0,0,0,0,0,133,0,0,0,48,0,0,0}, (const void *)(gm_sv732pptj1lih), {9,0,0,0,0,0,0,0}}};
const gm_k5e1r4pi5oj_t gm_k5e1r4pi5oj[1] __attribute__((aligned(8))) = {{(const void *)(gm_suiab49hlgv7g), {24,0,0,0,0,0,0,0,128,1,0,0,52,0,0,0}, (const void *)(gm_sijd693t5ccnb), {3,0,0,0,0,0,0,0}}};
const gm_k65opt6g4vq_t gm_k65opt6g4vq[1] __attribute__((aligned(8))) = {{(const void *)(gm_st4c97p4hek1p), {26,0,0,0,0,0,0,0,128,0,0,0,22,0,0,0}, (const void *)(gm_sq7k2sk4t9rbi), {10,0,0,0,0,0,0,0}}};
const gm_k75ddu6h5hv_t gm_k75ddu6h5hv[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,148,0,0,0,102,0,0,0}, (const void *)(gm_scsdqfqbhsgef), {10,0,0,0,0,0,0,0}}};
const gm_k93ip4f9vku_t gm_k93ip4f9vku[1] __attribute__((aligned(8))) = {{(const void *)(gm_soimgd0jo62fr), {27,0,0,0,0,0,0,0,17,1,0,0,47,0,0,0}, (const void *)(gm_s3123vvv2kgff), {19,0,0,0,0,0,0,0}}};
const gm_kb2go92uedh_t gm_kb2go92uedh[1] __attribute__((aligned(8))) = {{(const void *)(gm_spit8mdn0781q), {25,0,0,0,0,0,0,0,247,1,0,0,33,0,0,0}, (const void *)(gm_slu92ianijdhp), {6,0,0,0,0,0,0,0}}};
const gm_kbjuehk73tp_t gm_kbjuehk73tp[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb7e7uf3pvdko), {25,0,0,0,0,0,0,0,72,0,0,0,18,0,0,0}, (const void *)(gm_stucn95m8hs6h), {8,0,0,0,0,0,0,0}}};
const gm_kegkt72eebj_t gm_kegkt72eebj[1] __attribute__((aligned(8))) = {{(const void *)(gm_sqp133sovb148), {24,0,0,0,0,0,0,0,46,0,0,0,18,0,0,0}, (const void *)(gm_sgc0gatbmtea3), {12,0,0,0,0,0,0,0}}};
const gm_kfm1qbbcsmt_t gm_kfm1qbbcsmt[1] __attribute__((aligned(8))) = {{(const void *)(gm_svn94halp7d1n), {21,0,0,0,0,0,0,0,95,1,0,0,10,0,0,0}, (const void *)(gm_st87fk7ojs4l8), {5,0,0,0,0,0,0,0}}};
const gm_kftmvu8ec95_t gm_kftmvu8ec95[1] __attribute__((aligned(8))) = {{(const void *)(gm_sc2qutubarto1), {23,0,0,0,0,0,0,0,226,2,0,0,14,0,0,0}, (const void *)(gm_srhtnnu7r6ead), {19,0,0,0,0,0,0,0}}};
const gm_khk00gk8s5j_t gm_khk00gk8s5j[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp8o48ld4n4jq), {23,0,0,0,0,0,0,0,211,0,0,0,23,0,0,0}, (const void *)(gm_saq8ri2pmi7o5), {18,0,0,0,0,0,0,0}}};
const gm_kihe7gkku11_t gm_kihe7gkku11[1] __attribute__((aligned(8))) = {{(const void *)(gm_sq7ohh8h77bn7), {25,0,0,0,0,0,0,0,134,0,0,0,13,0,0,0}, (const void *)(gm_sifqqc9n3eem2), {5,0,0,0,0,0,0,0}}};
const gm_kjqpf95jhcm_t gm_kjqpf95jhcm[1] __attribute__((aligned(8))) = {{(const void *)(gm_s8sgunk80orlb), {25,0,0,0,0,0,0,0,48,0,0,0,15,0,0,0}, (const void *)(gm_sq0vrp87uto2u), {11,0,0,0,0,0,0,0}}};
const gm_kjqtme9m883_t gm_kjqtme9m883[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb7e7uf3pvdko), {25,0,0,0,0,0,0,0,97,0,0,0,50,0,0,0}, (const void *)(gm_stucn95m8hs6h), {8,0,0,0,0,0,0,0}}};
const gm_kk5ukl25cch_t gm_kk5ukl25cch[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,139,0,0,0,10,0,0,0}, (const void *)(gm_sq2e6tj3vu7de), {9,0,0,0,0,0,0,0}}};
const gm_kkficfa4906_t gm_kkficfa4906[1] __attribute__((aligned(8))) = {{(const void *)(gm_sicq0s9qknrke), {24,0,0,0,0,0,0,0,219,0,0,0,30,0,0,0}, (const void *)(gm_sr249jcbafdbm), {7,0,0,0,0,0,0,0}}};
const gm_klgvvagp4ub_t gm_klgvvagp4ub[1] __attribute__((aligned(8))) = {{(const void *)(gm_sue4ionbe9lgh), {20,0,0,0,0,0,0,0,10,1,0,0,24,0,0,0}, (const void *)(gm_s1r58jmps9mcc), {6,0,0,0,0,0,0,0}}};
const gm_kmjl5rl264s_t gm_kmjl5rl264s[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb7e7uf3pvdko), {25,0,0,0,0,0,0,0,51,1,0,0,18,0,0,0}, (const void *)(gm_s0ugop4l95o1j), {5,0,0,0,0,0,0,0}}};
const gm_kmnip3ksasl_t gm_kmnip3ksasl[1] __attribute__((aligned(8))) = {{(const void *)(gm_soimgd0jo62fr), {27,0,0,0,0,0,0,0,179,0,0,0,14,0,0,0}, (const void *)(gm_sf022jqpe0964), {10,0,0,0,0,0,0,0}}};
const gm_knd9t7rk4d2_t gm_knd9t7rk4d2[1] __attribute__((aligned(8))) = {{(const void *)(gm_sfpg6jsb3cfp6), {22,0,0,0,0,0,0,0,252,0,0,0,83,0,0,0}, (const void *)(gm_stnv0suiruu5q), {10,0,0,0,0,0,0,0}}};
const gm_kq9hk6r9m7a_t gm_kq9hk6r9m7a[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbu4asq8trfta), {25,0,0,0,0,0,0,0,134,0,0,0,13,0,0,0}, (const void *)(gm_si85rrmr85cok), {11,0,0,0,0,0,0,0}}};
const gm_ks02qmb23ct_t gm_ks02qmb23ct[1] __attribute__((aligned(8))) = {{(const void *)(gm_sr1771cdvnoir), {22,0,0,0,0,0,0,0,113,0,0,0,18,0,0,0}, (const void *)(gm_scrt7dkgq6215), {9,0,0,0,0,0,0,0}}};
const gm_kuq117q63ko_t gm_kuq117q63ko[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,222,1,0,0,22,0,0,0}, (const void *)(gm_siapf4ssb1jv4), {4,0,0,0,0,0,0,0}}};
const gm_kurhtg5s6of_t gm_kurhtg5s6of[1] __attribute__((aligned(8))) = {{(const void *)(gm_s273937kcgkuc), {26,0,0,0,0,0,0,0,205,0,0,0,10,0,0,0}, (const void *)(gm_sd3gk7vifsfgq), {11,0,0,0,0,0,0,0}}};
const gm_kvki9q68d6f_t gm_kvki9q68d6f[1] __attribute__((aligned(8))) = {{(const void *)(gm_s2lvi3hi0vkjl), {29,0,0,0,0,0,0,0,200,2,0,0,36,0,0,0}, (const void *)(gm_skb7ep63k2hrh), {9,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl02lckpq8ae01_s[] = {NULL, NULL};
const gm_spec *const gm_tpl04hr2npsr626_s[] = {NULL};
const gm_spec *const gm_tpl06vq09a1bq44_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl0c6dqa77t4d7_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0eln6evo1vf9_s[] = {NULL};
const gm_spec *const gm_tpl0jqr8rur2t1a_s[] = {NULL};
const gm_spec *const gm_tpl0lggla435q5r_s[] = {NULL};
const gm_spec *const gm_tpl0uott3s3afvp_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl14n6ndgi62j1_s[] = {NULL, NULL};
const gm_spec *const gm_tpl150n44984e0j_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl1f5t4gadpj5n_s[] = {NULL};
const gm_spec *const gm_tpl1jgrbdjt2sm3_s[] = {NULL};
const gm_spec *const gm_tpl2d8hdhnr24pd_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl2jsq89buriv9_s[] = {NULL};
const gm_spec *const gm_tpl2lqr5lnbpsvm_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl2od99j0nh2ah_s[] = {NULL};
const gm_spec *const gm_tpl2qrjfa8j0fl5_s[] = {NULL, NULL};
const gm_spec *const gm_tpl2r84u6vnc58k_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl30bsqpfobjg8_s[] = {NULL};
const gm_spec *const gm_tpl3dghmndqn708_s[] = {NULL};
const gm_spec *const gm_tpl43ga74tkr85q_s[] = {NULL};
const gm_spec *const gm_tpl499l2fj2qs8e_s[] = {NULL};
const gm_spec *const gm_tpl4agmckd5aebn_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl4lt7abhi3ej4_s[] = {NULL};
const gm_spec *const gm_tpl5536lp5da6eq_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl56vmcuv96cg9_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5fhcgp5i42cd_s[] = {NULL};
const gm_spec *const gm_tpl5k9cbtln6m3f_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5prdhjdrg194_s[] = {&(gm_spec){32, 0, 0, 1, 0, 1, 0u, -1}, NULL};
const gm_spec *const gm_tpl5t4mm96lhl1f_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5uqj3jbiq5f0_s[] = {NULL};
const gm_spec *const gm_tpl6104ee3qfshr_s[] = {NULL};
const gm_spec *const gm_tpl63iuq3je4sbr_s[] = {NULL};
const gm_spec *const gm_tpl65nnuqtjd24o_s[] = {NULL};
const gm_spec *const gm_tpl6getk9kgh5bo_s[] = {NULL, NULL};
const gm_spec *const gm_tpl6ue06erksjt1_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl7dh44jmr11le_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl7hvv6i3t3o0k_s[] = {NULL, NULL};
const gm_spec *const gm_tpl83abvjjf3qd1_s[] = {NULL, NULL};
const gm_spec *const gm_tpl8lt5kipnmd64_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl8nmc259qeh4g_s[] = {NULL, NULL};
const gm_spec *const gm_tpl8ocve2bpsu72_s[] = {NULL};
const gm_spec *const gm_tpl8un84v07fkn8_s[] = {NULL, NULL};
const gm_spec *const gm_tpl8vbes2v6184u_s[] = {NULL};
const gm_spec *const gm_tpla93ou7df923g_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplaahjt316h1v3_s[] = {NULL};
const gm_spec *const gm_tplaemahh05v026_s[] = {NULL};
const gm_spec *const gm_tplaggdk85jgg2m_s[] = {NULL, NULL};
const gm_spec *const gm_tplahe50smef36f_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplaoj5r4tauejk_s[] = {NULL};
const gm_spec *const gm_tplb899rpghqa93_s[] = {NULL, NULL};
const gm_spec *const gm_tplbk0b4mqvvcga_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplbu8sthucqj1b_s[] = {NULL};
const gm_spec *const gm_tplc0d2186db2jt_s[] = {NULL};
const gm_spec *const gm_tplc1tlvqjnir84_s[] = {NULL};
const gm_spec *const gm_tplckqdtjm5kt6s_s[] = {NULL};
const gm_spec *const gm_tplcn6c0fsph4j2_s[] = {&(gm_spec){32, 0, 0, 1, 0, 1, 0u, -1}};
const gm_spec *const gm_tpldjbe17jhbkpg_s[] = {NULL, NULL};
const gm_spec *const gm_tpldlrsentitfg3_s[] = {NULL, NULL};
const gm_spec *const gm_tplds37t0q7le95_s[] = {NULL, NULL};
const gm_spec *const gm_tpldtv4ooqtkvgm_s[] = {&(gm_spec){32, 0, 0, 0, 0, 0, 0u, 2}};
const gm_spec *const gm_tplel5vi27dtinh_s[] = {NULL, NULL};
const gm_spec *const gm_tplenbiibap8tk7_s[] = {NULL, NULL};
const gm_spec *const gm_tplenpf051q0m4n_s[] = {&(gm_spec){32, 0, 0, 0, 0, 0, 0u, 1}, NULL};
const gm_spec *const gm_tpleoop2177apvc_s[] = {NULL, NULL};
const gm_spec *const gm_tplf3e41f3siie3_s[] = {&(gm_spec){32, 0, 0, 1, 0, 1, 0u, -1}, NULL, NULL};
const gm_spec *const gm_tplf579fe8ol0qp_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplfcj32ttpsd6a_s[] = {NULL, NULL};
const gm_spec *const gm_tplfeqb8rpdovoi_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplfqk35ejq39la_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplfrm74l83ht8l_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplg4866gcgr837_s[] = {NULL};
const gm_spec *const gm_tplgcrr0tu9874k_s[] = {NULL};
const gm_spec *const gm_tplge1jgdcvfbq1_s[] = {NULL};
const gm_spec *const gm_tplgj9d3igk4i62_s[] = {NULL};
const gm_spec *const gm_tplhgdgs8lv4h7d_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplicuqpjvsak60_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplidcjkf79g8le_s[] = {NULL};
const gm_spec *const gm_tpliig5tr0gjn5a_s[] = {NULL, NULL};
const gm_spec *const gm_tplilne6f8eq90i_s[] = {NULL};
const gm_spec *const gm_tpljc7kqi31f4d2_s[] = {NULL};
const gm_spec *const gm_tpljf9iocqf0fr6_s[] = {NULL};
const gm_spec *const gm_tpljnlsd7076tqd_s[] = {NULL, NULL};
const gm_spec *const gm_tplkjc1g73er3ub_s[] = {NULL};
const gm_spec *const gm_tpll6ilme09pr0p_s[] = {NULL};
const gm_spec *const gm_tpll6udkhd3c609_s[] = {NULL};
const gm_spec *const gm_tpll733hu18149l_s[] = {NULL, NULL};
const gm_spec *const gm_tpllhk8pmjfso1j_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplljgqo309tg8i_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpllmseu8g0oa4p_s[] = {NULL};
const gm_spec *const gm_tplm2m182mt5ljj_s[] = {NULL};
const gm_spec *const gm_tplm3f7baid20me_s[] = {NULL, NULL};
const gm_spec *const gm_tplm61d8mlvmepm_s[] = {NULL};
const gm_spec *const gm_tplmekan10d5buf_s[] = {NULL};
const gm_spec *const gm_tplmjku4vg3eupf_s[] = {NULL, NULL};
const gm_spec *const gm_tplmtbqa0nc7h18_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpln3iqs8rl9pjm_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpln3oiikkmeckc_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplnc4en2s3t0da_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplnhago9qukj35_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplnko388ar3ptd_s[] = {NULL};
const gm_spec *const gm_tplnlqa25lecq48_s[] = {NULL, NULL};
const gm_spec *const gm_tplno0m596p67h3_s[] = {NULL};
const gm_spec *const gm_tplnqsd884dfb2a_s[] = {NULL, NULL};
const gm_spec *const gm_tplogq0vb9du4ii_s[] = {NULL, NULL};
const gm_spec *const gm_tplorj2ck0ovl7t_s[] = {NULL};
const gm_spec *const gm_tplovoda71kp04v_s[] = {NULL, NULL};
const gm_spec *const gm_tplppejvmdhpinm_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplpqhpj0im1h7j_s[] = {NULL};
const gm_spec *const gm_tplqbtvqd3a4g25_s[] = {NULL};
const gm_spec *const gm_tplqd2g84l5ne39_s[] = {NULL, NULL};
const gm_spec *const gm_tplqhugo4i82obv_s[] = {NULL, NULL};
const gm_spec *const gm_tplqjo10upi8bs6_s[] = {NULL};
const gm_spec *const gm_tplrivm1rlf1ps3_s[] = {NULL, NULL};
const gm_spec *const gm_tplrmoc4ag4eqrb_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplrsj391bsgr1p_s[] = {NULL};
const gm_spec *const gm_tpls80s4u4ujepk_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplsbregmem9vqn_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplsium7cte609m_s[] = {NULL};
const gm_spec *const gm_tplsk61arhvk7g4_s[] = {NULL, NULL};
const gm_spec *const gm_tplsl1s2bnhtmnn_s[] = {NULL, NULL};
const gm_spec *const gm_tplsr04d24s66dg_s[] = {NULL};
const gm_spec *const gm_tplsrms2036pbmr_s[] = {NULL, NULL};
const gm_spec *const gm_tplsrr43aau9tgs_s[] = {NULL};
const gm_spec *const gm_tplt7tm5142l0mh_s[] = {NULL, NULL};
const gm_spec *const gm_tpltntsi389cfqq_s[] = {NULL, NULL};
const gm_spec *const gm_tplts1d4nefj5gf_s[] = {NULL, NULL};
const gm_spec *const gm_tplu9669cm9mqja_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpluc9sbr66n218_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplucd2r10hh63v_s[] = {NULL, NULL};
const gm_spec *const gm_tpluhfd3hvppdji_s[] = {NULL, NULL};
const gm_spec *const gm_tpluoji9akrnj9c_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpluue9jh13g9df_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplvcccam8nulr1_s[] = {NULL, NULL};
const gm_spec *const gm_tplvonunpuh0kn8_s[] = {NULL};
const gm_spec *const gm_tplvvra4j0j9pnt_s[] = {NULL};
const gm_tmpl gm_tpl09r2acmjpthi = {3u, gm_tpl09r2acmjpthi_p, gm_tpl09r2acmjpthi_i, gm_tpl09r2acmjpthi_s};
const gm_tmpl gm_tpl0djpliea0o38 = {7u, gm_tpl0djpliea0o38_p, gm_tpl0djpliea0o38_i, gm_tpl0djpliea0o38_s};
const gm_tmpl gm_tpl12e8u6hvkejb = {2u, gm_tpl12e8u6hvkejb_p, gm_tpl12e8u6hvkejb_i, gm_tpl12e8u6hvkejb_s};
const gm_tmpl gm_tpl13c887f2o944 = {1u, gm_tpl13c887f2o944_p, gm_tpl13c887f2o944_i, gm_tpl13c887f2o944_s};
const gm_tmpl gm_tpl149k5asebpko = {1u, gm_tpl149k5asebpko_p, gm_tpl149k5asebpko_i, gm_tpl149k5asebpko_s};
const gm_tmpl gm_tpl17l9mok2be4a = {1u, gm_tpl17l9mok2be4a_p, gm_tpl17l9mok2be4a_i, gm_tpl17l9mok2be4a_s};
const gm_tmpl gm_tpl18roma1gvhpk = {1u, gm_tpl18roma1gvhpk_p, gm_tpl18roma1gvhpk_i, gm_tpl18roma1gvhpk_s};
const gm_tmpl gm_tpl1f7c1o805fpf = {1u, gm_tpl1f7c1o805fpf_p, gm_tpl1f7c1o805fpf_i, gm_tpl1f7c1o805fpf_s};
const gm_tmpl gm_tpl1in0d1s2ofai = {2u, gm_tpl1in0d1s2ofai_p, gm_tpl1in0d1s2ofai_i, gm_tpl1in0d1s2ofai_s};
const gm_tmpl gm_tpl1nu6rmh8q2pa = {3u, gm_tpl1nu6rmh8q2pa_p, gm_tpl1nu6rmh8q2pa_i, gm_tpl1nu6rmh8q2pa_s};
const gm_tmpl gm_tpl1sdu3l536hkg = {5u, gm_tpl1sdu3l536hkg_p, gm_tpl1sdu3l536hkg_i, gm_tpl1sdu3l536hkg_s};
const gm_tmpl gm_tpl21lvst2ss96k = {4u, gm_tpl21lvst2ss96k_p, gm_tpl21lvst2ss96k_i, gm_tpl21lvst2ss96k_s};
const gm_tmpl gm_tpl29pahnav2feq = {3u, gm_tpl29pahnav2feq_p, gm_tpl29pahnav2feq_i, gm_tpl29pahnav2feq_s};
const gm_tmpl gm_tpl2qrjfa8j0fl5 = {2u, gm_tpl2qrjfa8j0fl5_p, gm_tpl2qrjfa8j0fl5_i, gm_tpl2qrjfa8j0fl5_s};
const gm_tmpl gm_tpl32a3esdpchum = {3u, gm_tpl32a3esdpchum_p, gm_tpl32a3esdpchum_i, gm_tpl32a3esdpchum_s};
const gm_tmpl gm_tpl3bnq2anocte9 = {1u, gm_tpl3bnq2anocte9_p, gm_tpl3bnq2anocte9_i, gm_tpl3bnq2anocte9_s};
const gm_tmpl gm_tpl3crcnfsq9afg = {2u, gm_tpl3crcnfsq9afg_p, gm_tpl3crcnfsq9afg_i, gm_tpl3crcnfsq9afg_s};
const gm_tmpl gm_tpl3melp777ubs8 = {1u, gm_tpl3melp777ubs8_p, gm_tpl3melp777ubs8_i, gm_tpl3melp777ubs8_s};
const gm_tmpl gm_tpl4aenjc55fjmk = {4u, gm_tpl4aenjc55fjmk_p, gm_tpl4aenjc55fjmk_i, gm_tpl4aenjc55fjmk_s};
const gm_tmpl gm_tpl4bj6lgqq92ev = {2u, gm_tpl4bj6lgqq92ev_p, gm_tpl4bj6lgqq92ev_i, gm_tpl4bj6lgqq92ev_s};
const gm_tmpl gm_tpl4esqdh06rpvt = {2u, gm_tpl4esqdh06rpvt_p, gm_tpl4esqdh06rpvt_i, gm_tpl4esqdh06rpvt_s};
const gm_tmpl gm_tpl570sljg0ivt5 = {3u, gm_tpl570sljg0ivt5_p, gm_tpl570sljg0ivt5_i, gm_tpl570sljg0ivt5_s};
const gm_tmpl gm_tpl58k6ai39p40h = {2u, gm_tpl58k6ai39p40h_p, gm_tpl58k6ai39p40h_i, gm_tpl58k6ai39p40h_s};
const gm_tmpl gm_tpl5g8f9c4f30p4 = {1u, gm_tpl5g8f9c4f30p4_p, gm_tpl5g8f9c4f30p4_i, gm_tpl5g8f9c4f30p4_s};
const gm_tmpl gm_tpl5gt902348obb = {1u, gm_tpl5gt902348obb_p, gm_tpl5gt902348obb_i, gm_tpl5gt902348obb_s};
const gm_tmpl gm_tpl5k9cbtln6m3f = {2u, gm_tpl5k9cbtln6m3f_p, gm_tpl5k9cbtln6m3f_i, gm_tpl5k9cbtln6m3f_s};
const gm_tmpl gm_tpl5m0ku1mi16i0 = {2u, gm_tpl5m0ku1mi16i0_p, gm_tpl5m0ku1mi16i0_i, gm_tpl5m0ku1mi16i0_s};
const gm_tmpl gm_tpl5ncc9ksm4v9s = {1u, gm_tpl5ncc9ksm4v9s_p, gm_tpl5ncc9ksm4v9s_i, gm_tpl5ncc9ksm4v9s_s};
const gm_tmpl gm_tpl5sv1c5aseav3 = {2u, gm_tpl5sv1c5aseav3_p, gm_tpl5sv1c5aseav3_i, gm_tpl5sv1c5aseav3_s};
const gm_tmpl gm_tpl5svfna5ij5ui = {3u, gm_tpl5svfna5ij5ui_p, gm_tpl5svfna5ij5ui_i, gm_tpl5svfna5ij5ui_s};
const gm_tmpl gm_tpl6bbk9j7tkvf7 = {5u, gm_tpl6bbk9j7tkvf7_p, gm_tpl6bbk9j7tkvf7_i, gm_tpl6bbk9j7tkvf7_s};
const gm_tmpl gm_tpl6bjoajp2fh2n = {8u, gm_tpl6bjoajp2fh2n_p, gm_tpl6bjoajp2fh2n_i, gm_tpl6bjoajp2fh2n_s};
const gm_tmpl gm_tpl6boglt2rkmh4 = {1u, gm_tpl6boglt2rkmh4_p, gm_tpl6boglt2rkmh4_i, gm_tpl6boglt2rkmh4_s};
const gm_tmpl gm_tpl6cs6ch4uvrua = {1u, gm_tpl6cs6ch4uvrua_p, gm_tpl6cs6ch4uvrua_i, gm_tpl6cs6ch4uvrua_s};
const gm_tmpl gm_tpl6jo4mmkdq2l1 = {1u, gm_tpl6jo4mmkdq2l1_p, gm_tpl6jo4mmkdq2l1_i, gm_tpl6jo4mmkdq2l1_s};
const gm_tmpl gm_tpl6lglgm4h86cm = {3u, gm_tpl6lglgm4h86cm_p, gm_tpl6lglgm4h86cm_i, gm_tpl6lglgm4h86cm_s};
const gm_tmpl gm_tpl6qj65gvm8vp3 = {5u, gm_tpl6qj65gvm8vp3_p, gm_tpl6qj65gvm8vp3_i, gm_tpl6qj65gvm8vp3_s};
const gm_tmpl gm_tpl6r9reg6pnruq = {1u, gm_tpl6r9reg6pnruq_p, gm_tpl6r9reg6pnruq_i, gm_tpl6r9reg6pnruq_s};
const gm_tmpl gm_tpl74mr52kbqst5 = {1u, gm_tpl74mr52kbqst5_p, gm_tpl74mr52kbqst5_i, gm_tpl74mr52kbqst5_s};
const gm_tmpl gm_tpl77gpruiccsl2 = {1u, gm_tpl77gpruiccsl2_p, gm_tpl77gpruiccsl2_i, gm_tpl77gpruiccsl2_s};
const gm_tmpl gm_tpl7aoj9fb7u714 = {2u, gm_tpl7aoj9fb7u714_p, gm_tpl7aoj9fb7u714_i, gm_tpl7aoj9fb7u714_s};
const gm_tmpl gm_tpl7q3877j711qc = {3u, gm_tpl7q3877j711qc_p, gm_tpl7q3877j711qc_i, gm_tpl7q3877j711qc_s};
const gm_tmpl gm_tpl8s8bnem30e1s = {2u, gm_tpl8s8bnem30e1s_p, gm_tpl8s8bnem30e1s_i, gm_tpl8s8bnem30e1s_s};
const gm_tmpl gm_tpl955dep3t38r6 = {1u, gm_tpl955dep3t38r6_p, gm_tpl955dep3t38r6_i, gm_tpl955dep3t38r6_s};
const gm_tmpl gm_tpl9sifsarv7t06 = {1u, gm_tpl9sifsarv7t06_p, gm_tpl9sifsarv7t06_i, gm_tpl9sifsarv7t06_s};
const gm_tmpl gm_tpla843kfhqtvit = {2u, gm_tpla843kfhqtvit_p, gm_tpla843kfhqtvit_i, gm_tpla843kfhqtvit_s};
const gm_tmpl gm_tplablvqji1bpu7 = {1u, gm_tplablvqji1bpu7_p, gm_tplablvqji1bpu7_i, gm_tplablvqji1bpu7_s};
const gm_tmpl gm_tplancpnb63qiq5 = {3u, gm_tplancpnb63qiq5_p, gm_tplancpnb63qiq5_i, gm_tplancpnb63qiq5_s};
const gm_tmpl gm_tplaos6tmpdtrie = {2u, gm_tplaos6tmpdtrie_p, gm_tplaos6tmpdtrie_i, gm_tplaos6tmpdtrie_s};
const gm_tmpl gm_tplaq7jlj8i0s87 = {1u, gm_tplaq7jlj8i0s87_p, gm_tplaq7jlj8i0s87_i, gm_tplaq7jlj8i0s87_s};
const gm_tmpl gm_tplb05kqqtmbu7v = {3u, gm_tplb05kqqtmbu7v_p, gm_tplb05kqqtmbu7v_i, gm_tplb05kqqtmbu7v_s};
const gm_tmpl gm_tplb52vln6fobrq = {1u, gm_tplb52vln6fobrq_p, gm_tplb52vln6fobrq_i, gm_tplb52vln6fobrq_s};
const gm_tmpl gm_tplbbb2359ajcoh = {1u, gm_tplbbb2359ajcoh_p, gm_tplbbb2359ajcoh_i, gm_tplbbb2359ajcoh_s};
const gm_tmpl gm_tplbds86ojmcoik = {2u, gm_tplbds86ojmcoik_p, gm_tplbds86ojmcoik_i, gm_tplbds86ojmcoik_s};
const gm_tmpl gm_tplbk0b4mqvvcga = {4u, gm_tplbk0b4mqvvcga_p, gm_tplbk0b4mqvvcga_i, gm_tplbk0b4mqvvcga_s};
const gm_tmpl gm_tplbk1k026jl879 = {2u, gm_tplbk1k026jl879_p, gm_tplbk1k026jl879_i, gm_tplbk1k026jl879_s};
const gm_tmpl gm_tplc1emmpcosf7b = {2u, gm_tplc1emmpcosf7b_p, gm_tplc1emmpcosf7b_i, gm_tplc1emmpcosf7b_s};
const gm_tmpl gm_tpld5inhq0v5s9r = {2u, gm_tpld5inhq0v5s9r_p, gm_tpld5inhq0v5s9r_i, gm_tpld5inhq0v5s9r_s};
const gm_tmpl gm_tpldftt3jdrahlt = {2u, gm_tpldftt3jdrahlt_p, gm_tpldftt3jdrahlt_i, gm_tpldftt3jdrahlt_s};
const gm_tmpl gm_tpldq0sm30o8mph = {2u, gm_tpldq0sm30o8mph_p, gm_tpldq0sm30o8mph_i, gm_tpldq0sm30o8mph_s};
const gm_tmpl gm_tpldqr3c69jgnqi = {1u, gm_tpldqr3c69jgnqi_p, gm_tpldqr3c69jgnqi_i, gm_tpldqr3c69jgnqi_s};
const gm_tmpl gm_tple377dkn6pj7u = {1u, gm_tple377dkn6pj7u_p, gm_tple377dkn6pj7u_i, gm_tple377dkn6pj7u_s};
const gm_tmpl gm_tple7qj0fr2tlub = {1u, gm_tple7qj0fr2tlub_p, gm_tple7qj0fr2tlub_i, gm_tple7qj0fr2tlub_s};
const gm_tmpl gm_tple87ca4est7gh = {1u, gm_tple87ca4est7gh_p, gm_tple87ca4est7gh_i, gm_tple87ca4est7gh_s};
const gm_tmpl gm_tplel5vi27dtinh = {2u, gm_tplel5vi27dtinh_p, gm_tplel5vi27dtinh_i, gm_tplel5vi27dtinh_s};
const gm_tmpl gm_tpleonu21sc9fi7 = {2u, gm_tpleonu21sc9fi7_p, gm_tpleonu21sc9fi7_i, gm_tpleonu21sc9fi7_s};
const gm_tmpl gm_tplep2l66hmuvrc = {3u, gm_tplep2l66hmuvrc_p, gm_tplep2l66hmuvrc_i, gm_tplep2l66hmuvrc_s};
const gm_tmpl gm_tplfgpjeqkl6ivg = {5u, gm_tplfgpjeqkl6ivg_p, gm_tplfgpjeqkl6ivg_i, gm_tplfgpjeqkl6ivg_s};
const gm_tmpl gm_tplfo19v5itil8t = {2u, gm_tplfo19v5itil8t_p, gm_tplfo19v5itil8t_i, gm_tplfo19v5itil8t_s};
const gm_tmpl gm_tplfoosl93e8k5t = {1u, gm_tplfoosl93e8k5t_p, gm_tplfoosl93e8k5t_i, gm_tplfoosl93e8k5t_s};
const gm_tmpl gm_tplfuin6hfnfo1c = {1u, gm_tplfuin6hfnfo1c_p, gm_tplfuin6hfnfo1c_i, gm_tplfuin6hfnfo1c_s};
const gm_tmpl gm_tplg21rd4as3ph6 = {3u, gm_tplg21rd4as3ph6_p, gm_tplg21rd4as3ph6_i, gm_tplg21rd4as3ph6_s};
const gm_tmpl gm_tplg4866gcgr837 = {1u, gm_tplg4866gcgr837_p, gm_tplg4866gcgr837_i, gm_tplg4866gcgr837_s};
const gm_tmpl gm_tplgclcdp539fpt = {2u, gm_tplgclcdp539fpt_p, gm_tplgclcdp539fpt_i, gm_tplgclcdp539fpt_s};
const gm_tmpl gm_tplgcrr0tu9874k = {1u, gm_tplgcrr0tu9874k_p, gm_tplgcrr0tu9874k_i, gm_tplgcrr0tu9874k_s};
const gm_tmpl gm_tplgnobkmf75b9i = {4u, gm_tplgnobkmf75b9i_p, gm_tplgnobkmf75b9i_i, gm_tplgnobkmf75b9i_s};
const gm_tmpl gm_tplgursfbit7uc3 = {2u, gm_tplgursfbit7uc3_p, gm_tplgursfbit7uc3_i, gm_tplgursfbit7uc3_s};
const gm_tmpl gm_tplgv9va17kt7ll = {1u, gm_tplgv9va17kt7ll_p, gm_tplgv9va17kt7ll_i, gm_tplgv9va17kt7ll_s};
const gm_tmpl gm_tplhq496kul059l = {3u, gm_tplhq496kul059l_p, gm_tplhq496kul059l_i, gm_tplhq496kul059l_s};
const gm_tmpl gm_tpli1qpa76dm073 = {1u, gm_tpli1qpa76dm073_p, gm_tpli1qpa76dm073_i, gm_tpli1qpa76dm073_s};
const gm_tmpl gm_tplin004j5gtkru = {1u, gm_tplin004j5gtkru_p, gm_tplin004j5gtkru_i, gm_tplin004j5gtkru_s};
const gm_tmpl gm_tpliucrr7pqi5es = {1u, gm_tpliucrr7pqi5es_p, gm_tpliucrr7pqi5es_i, gm_tpliucrr7pqi5es_s};
const gm_tmpl gm_tplj0gsm7o2gn84 = {3u, gm_tplj0gsm7o2gn84_p, gm_tplj0gsm7o2gn84_i, gm_tplj0gsm7o2gn84_s};
const gm_tmpl gm_tplj78420ela1cg = {1u, gm_tplj78420ela1cg_p, gm_tplj78420ela1cg_i, gm_tplj78420ela1cg_s};
const gm_tmpl gm_tpljg9idve5dgca = {2u, gm_tpljg9idve5dgca_p, gm_tpljg9idve5dgca_i, gm_tpljg9idve5dgca_s};
const gm_tmpl gm_tpljlq7g92vhf83 = {2u, gm_tpljlq7g92vhf83_p, gm_tpljlq7g92vhf83_i, gm_tpljlq7g92vhf83_s};
const gm_tmpl gm_tpljp04bm7luf3o = {4u, gm_tpljp04bm7luf3o_p, gm_tpljp04bm7luf3o_i, gm_tpljp04bm7luf3o_s};
const gm_tmpl gm_tpljucl1tv02je2 = {1u, gm_tpljucl1tv02je2_p, gm_tpljucl1tv02je2_i, gm_tpljucl1tv02je2_s};
const gm_tmpl gm_tplk5o80h990o81 = {1u, gm_tplk5o80h990o81_p, gm_tplk5o80h990o81_i, gm_tplk5o80h990o81_s};
const gm_tmpl gm_tplld08lp5kl07i = {1u, gm_tplld08lp5kl07i_p, gm_tplld08lp5kl07i_i, gm_tplld08lp5kl07i_s};
const gm_tmpl gm_tplld9eu0oenqb7 = {6u, gm_tplld9eu0oenqb7_p, gm_tplld9eu0oenqb7_i, gm_tplld9eu0oenqb7_s};
const gm_tmpl gm_tplljgqo309tg8i = {3u, gm_tplljgqo309tg8i_p, gm_tplljgqo309tg8i_i, gm_tplljgqo309tg8i_s};
const gm_tmpl gm_tplloue1uueuiig = {1u, gm_tplloue1uueuiig_p, gm_tplloue1uueuiig_i, gm_tplloue1uueuiig_s};
const gm_tmpl gm_tpllvdurmh7ms7p = {1u, gm_tpllvdurmh7ms7p_p, gm_tpllvdurmh7ms7p_i, gm_tpllvdurmh7ms7p_s};
const gm_tmpl gm_tplm26197gg11b1 = {2u, gm_tplm26197gg11b1_p, gm_tplm26197gg11b1_i, gm_tplm26197gg11b1_s};
const gm_tmpl gm_tplm3f7baid20me = {2u, gm_tplm3f7baid20me_p, gm_tplm3f7baid20me_i, gm_tplm3f7baid20me_s};
const gm_tmpl gm_tplmkgblgbo7imb = {1u, gm_tplmkgblgbo7imb_p, gm_tplmkgblgbo7imb_i, gm_tplmkgblgbo7imb_s};
const gm_tmpl gm_tplmo7la5fccbum = {1u, gm_tplmo7la5fccbum_p, gm_tplmo7la5fccbum_i, gm_tplmo7la5fccbum_s};
const gm_tmpl gm_tpln7alt1hrab2m = {3u, gm_tpln7alt1hrab2m_p, gm_tpln7alt1hrab2m_i, gm_tpln7alt1hrab2m_s};
const gm_tmpl gm_tplni8hldscvkpt = {4u, gm_tplni8hldscvkpt_p, gm_tplni8hldscvkpt_i, gm_tplni8hldscvkpt_s};
const gm_tmpl gm_tplnitaca1dp5li = {2u, gm_tplnitaca1dp5li_p, gm_tplnitaca1dp5li_i, gm_tplnitaca1dp5li_s};
const gm_tmpl gm_tplnko388ar3ptd = {1u, gm_tplnko388ar3ptd_p, gm_tplnko388ar3ptd_i, gm_tplnko388ar3ptd_s};
const gm_tmpl gm_tplnrfprs01gfmj = {1u, gm_tplnrfprs01gfmj_p, gm_tplnrfprs01gfmj_i, gm_tplnrfprs01gfmj_s};
const gm_tmpl gm_tplntci9ovg2hdj = {1u, gm_tplntci9ovg2hdj_p, gm_tplntci9ovg2hdj_i, gm_tplntci9ovg2hdj_s};
const gm_tmpl gm_tplo203818ggfa8 = {1u, gm_tplo203818ggfa8_p, gm_tplo203818ggfa8_i, gm_tplo203818ggfa8_s};
const gm_tmpl gm_tplo4cs7gli8ts2 = {3u, gm_tplo4cs7gli8ts2_p, gm_tplo4cs7gli8ts2_i, gm_tplo4cs7gli8ts2_s};
const gm_tmpl gm_tplo5614u5649ka = {3u, gm_tplo5614u5649ka_p, gm_tplo5614u5649ka_i, gm_tplo5614u5649ka_s};
const gm_tmpl gm_tploa995k06npbj = {2u, gm_tploa995k06npbj_p, gm_tploa995k06npbj_i, gm_tploa995k06npbj_s};
const gm_tmpl gm_tplodcipjau6eqr = {2u, gm_tplodcipjau6eqr_p, gm_tplodcipjau6eqr_i, gm_tplodcipjau6eqr_s};
const gm_tmpl gm_tplogq0vb9du4ii = {2u, gm_tplogq0vb9du4ii_p, gm_tplogq0vb9du4ii_i, gm_tplogq0vb9du4ii_s};
const gm_tmpl gm_tploj4uaptg6qnk = {2u, gm_tploj4uaptg6qnk_p, gm_tploj4uaptg6qnk_i, gm_tploj4uaptg6qnk_s};
const gm_tmpl gm_tplomrgvu31uqof = {1u, gm_tplomrgvu31uqof_p, gm_tplomrgvu31uqof_i, gm_tplomrgvu31uqof_s};
const gm_tmpl gm_tplpehi2hdi7j7m = {3u, gm_tplpehi2hdi7j7m_p, gm_tplpehi2hdi7j7m_i, gm_tplpehi2hdi7j7m_s};
const gm_tmpl gm_tplpgeniqejbt43 = {3u, gm_tplpgeniqejbt43_p, gm_tplpgeniqejbt43_i, gm_tplpgeniqejbt43_s};
const gm_tmpl gm_tplplkqcb01ocrd = {1u, gm_tplplkqcb01ocrd_p, gm_tplplkqcb01ocrd_i, gm_tplplkqcb01ocrd_s};
const gm_tmpl gm_tplq11vafeh61qd = {1u, gm_tplq11vafeh61qd_p, gm_tplq11vafeh61qd_i, gm_tplq11vafeh61qd_s};
const gm_tmpl gm_tplq2jm9n7vekeo = {1u, gm_tplq2jm9n7vekeo_p, gm_tplq2jm9n7vekeo_i, gm_tplq2jm9n7vekeo_s};
const gm_tmpl gm_tplq7f1db7of7bn = {1u, gm_tplq7f1db7of7bn_p, gm_tplq7f1db7of7bn_i, gm_tplq7f1db7of7bn_s};
const gm_tmpl gm_tplqp3jlt332oq5 = {1u, gm_tplqp3jlt332oq5_p, gm_tplqp3jlt332oq5_i, gm_tplqp3jlt332oq5_s};
const gm_tmpl gm_tplqpg9790rv4ki = {1u, gm_tplqpg9790rv4ki_p, gm_tplqpg9790rv4ki_i, gm_tplqpg9790rv4ki_s};
const gm_tmpl gm_tplr1if0cs3oolt = {1u, gm_tplr1if0cs3oolt_p, gm_tplr1if0cs3oolt_i, gm_tplr1if0cs3oolt_s};
const gm_tmpl gm_tplrvl1hqu8hbkh = {2u, gm_tplrvl1hqu8hbkh_p, gm_tplrvl1hqu8hbkh_i, gm_tplrvl1hqu8hbkh_s};
const gm_tmpl gm_tpls5kpq7mskrde = {1u, gm_tpls5kpq7mskrde_p, gm_tpls5kpq7mskrde_i, gm_tpls5kpq7mskrde_s};
const gm_tmpl gm_tplsfrupsaoln3v = {3u, gm_tplsfrupsaoln3v_p, gm_tplsfrupsaoln3v_i, gm_tplsfrupsaoln3v_s};
const gm_tmpl gm_tplsil8jb9ng0ao = {1u, gm_tplsil8jb9ng0ao_p, gm_tplsil8jb9ng0ao_i, gm_tplsil8jb9ng0ao_s};
const gm_tmpl gm_tplsogg2sp0m9p9 = {2u, gm_tplsogg2sp0m9p9_p, gm_tplsogg2sp0m9p9_i, gm_tplsogg2sp0m9p9_s};
const gm_tmpl gm_tplt392n8hqfhn9 = {1u, gm_tplt392n8hqfhn9_p, gm_tplt392n8hqfhn9_i, gm_tplt392n8hqfhn9_s};
const gm_tmpl gm_tplt71r3qrvms75 = {2u, gm_tplt71r3qrvms75_p, gm_tplt71r3qrvms75_i, gm_tplt71r3qrvms75_s};
const gm_tmpl gm_tpltdbm1hrk9ig9 = {1u, gm_tpltdbm1hrk9ig9_p, gm_tpltdbm1hrk9ig9_i, gm_tpltdbm1hrk9ig9_s};
const gm_tmpl gm_tpltdh9l4qjtpek = {1u, gm_tpltdh9l4qjtpek_p, gm_tpltdh9l4qjtpek_i, gm_tpltdh9l4qjtpek_s};
const gm_tmpl gm_tpltng0q64u6p80 = {2u, gm_tpltng0q64u6p80_p, gm_tpltng0q64u6p80_i, gm_tpltng0q64u6p80_s};
const gm_tmpl gm_tpltnu092iqmfdd = {9u, gm_tpltnu092iqmfdd_p, gm_tpltnu092iqmfdd_i, gm_tpltnu092iqmfdd_s};
const gm_tmpl gm_tplu272587ugnvi = {2u, gm_tplu272587ugnvi_p, gm_tplu272587ugnvi_i, gm_tplu272587ugnvi_s};
const gm_tmpl gm_tplu5a7am6918r4 = {1u, gm_tplu5a7am6918r4_p, gm_tplu5a7am6918r4_i, gm_tplu5a7am6918r4_s};
const gm_tmpl gm_tplu7k4jvnnpqko = {1u, gm_tplu7k4jvnnpqko_p, gm_tplu7k4jvnnpqko_i, gm_tplu7k4jvnnpqko_s};
const gm_tmpl gm_tplugm36655v1ns = {1u, gm_tplugm36655v1ns_p, gm_tplugm36655v1ns_i, gm_tplugm36655v1ns_s};
const gm_tmpl gm_tplvi7pmohm1ihu = {1u, gm_tplvi7pmohm1ihu_p, gm_tplvi7pmohm1ihu_i, gm_tplvi7pmohm1ihu_s};
const gm_tmpl_piece gm_tpl01fkj9ukhaa3_p[] = {{gm_s9uf4t24m7c3t, 30}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl07e4gjk0ub6d_p[] = {{gm_sj9co2vp4uudk, 12}, {gm_snenkhfev166s, 2}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl09kglfpefe8i_p[] = {{gm_s4v9747a9b85a, 10}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl1063t2ivhtlr_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s93tg822331tb, 5}, {gm_sfdbfrv46lihd, 1}, {gm_skm9gd7ffroa4, 6}};
const gm_tmpl_piece gm_tpl10tenob4hk5k_p[] = {{gm_sd5giovmg2s7p, 16}, {gm_s9p1knha37i5h, 26}, {gm_s4hv5fsmnuq3r, 14}};
const gm_tmpl_piece gm_tpl16gsv91msflc_p[] = {{gm_sce79e7st00ad, 3}, {gm_sie82oc0ua5dm, 2}};
const gm_tmpl_piece gm_tpl1a3usdkusvtq_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s9g30d9lksra5, 2}, {gm_s8p032eorpf80, 2}};
const gm_tmpl_piece gm_tpl1q6o13b940dg_p[] = {{gm_smi31ifpstnmf, 8}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl25kthbf516e6_p[] = {{gm_sn9ukk6hbsimm, 2}, {gm_svc1hcla4tqfb, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl2r84u6vnc58k_p[] = {{gm_sdhddtlu453l5, 12}, {gm_sjdk7e5fs4top, 5}, {gm_s2bnc7q68giqi, 16}, {gm_st8h6qvqu7ddb, 29}, {gm_sfurr787jvkcg, 5}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tpl2uf0gbqi8flv_p[] = {{gm_spot2fttpejmn, 16}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl33em4maossan_p[] = {{gm_s07uhsrd798kj, 8}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl34tavcs9635o_p[] = {{gm_sv1f0l9ks3lvu, 24}, {gm_spni6j7splqto, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl386j11hdkrib_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl3pvc6fn0aqps_p[] = {{gm_s81f5igr577he, 13}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl43224j8old0s_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_snja4gioias3h, 18}};
const gm_tmpl_piece gm_tpl461nvut9qmgp_p[] = {{gm_snbque26o7lbi, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl46u099ch4aa2_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sdealia24icjj, 39}};
const gm_tmpl_piece gm_tpl48l20a2sm5r0_p[] = {{gm_s9m3j0a689sgs, 14}, {gm_sj590i96vb5mc, 77}};
const gm_tmpl_piece gm_tpl499l2fj2qs8e_p[] = {{gm_su71itml70ikf, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl4clb07vpsm45_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s2c5ns5u9qs90, 34}, {gm_sfusuld9q5ekv, 43}};
const gm_tmpl_piece gm_tpl4ht4dp62es1n_p[] = {{gm_svv63hse0pejb, 17}, {gm_smaq5hrff6a5d, 55}};
const gm_tmpl_piece gm_tpl4iu2nfn1okgb_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s19d3jvdogm6m, 6}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl4v50lsgojquh_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_ssvhg9e7o4lcq, 31}, {gm_sq44pip3d42v7, 42}};
const gm_tmpl_piece gm_tpl5a2cf520ffq7_p[] = {{gm_s1g69u68g0ra5, 2}, {gm_s63sdk1k9i999, 48}};
const gm_tmpl_piece gm_tpl5g8f9c4f30p4_p[] = {{gm_sptnm8c6c52dr, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5ib07ttm8l1f_p[] = {{gm_st3rinvb6uq73, 34}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tpl5k9cbtln6m3f_p[] = {{gm_sqhtkmjf7oi52, 23}, {gm_s064stgnpegia, 22}, {gm_sacb3se3fesb8, 28}};
const gm_tmpl_piece gm_tpl64ltc7suc5qg_p[] = {{gm_smooaouqmm8dj, 1}, {gm_sr4qbrk6tlgaa, 0}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl6gp425a13qgr_p[] = {{gm_sk754mj3p1el6, 1}, {gm_s2053hhvf16fm, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl6jvp14b95poe_p[] = {{gm_sdnsovsr4en9v, 48}, {gm_sfm9elkq6bn2e, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl6salfcvi63n2_p[] = {{gm_ssud7c614kqjt, 4}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl725frec6ncea_p[] = {{gm_sjgjjqhek1h0r, 16}, {gm_sg5gdnrith2i6, 2}, {gm_s3tacjdl2ciei, 12}, {gm_snkldl7hr4htt, 3}, {gm_sn1seggk13bop, 3}};
const gm_tmpl_piece gm_tpl737bm31hf71o_p[] = {{gm_s3plkb3in5251, 8}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl74rusad95v1v_p[] = {{gm_sq1mn6f7h111r, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7bbfeces83t7_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smooaouqmm8dj, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl7dh44jmr11le_p[] = {{gm_so9fi6r28770a, 2}, {gm_s1asl1e1tvb0k, 1}, {gm_srv4dcfccuset, 2}, {gm_sr4qbrk6tlgaa, 0}, {gm_sg5gdnrith2i6, 2}, {gm_shrelr880pj0m, 6}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl7jm92eald8b2_p[] = {{gm_ste2c9ch6037f, 9}, {gm_sk754mj3p1el6, 1}, {gm_sfm8ps2e26dh1, 2}};
const gm_tmpl_piece gm_tpl7kp6007qjdtb_p[] = {{gm_s4g35ls4ma80g, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7ut0r685hcaa_p[] = {{gm_smrc1u3r4i5hd, 6}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl82jcbmk7trf0_p[] = {{gm_s0a4j68jvngao, 22}, {gm_sr244s00qj01d, 2}};
const gm_tmpl_piece gm_tpl8qio6t1f01je_p[] = {{gm_sqj30sl6emk0g, 48}, {gm_sr0ifp0tsc2o8, 81}};
const gm_tmpl_piece gm_tpl8s8bnem30e1s_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sekdm5lqg7176, 42}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl941gb7vu8kgv_p[] = {{gm_sl935l3jslu0o, 27}, {gm_seg7e1ca8e64l, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl9kqhb5r0uube_p[] = {{gm_snh0sl2cdagdn, 12}, {gm_s489g6hodd4uq, 43}};
const gm_tmpl_piece gm_tpl9red218f96cc_p[] = {{gm_sisa53plcfedi, 13}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl9v8qcr7jilen_p[] = {{gm_s2m4r2316r14d, 10}, {gm_se0oi28sapu01, 10}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpla6bh7vggjpkn_p[] = {{gm_sibf0f5c3eevi, 43}, {gm_s2n2lt307s79e, 39}};
const gm_tmpl_piece gm_tpla6iguqiv4jat_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sgks95jf6fs73, 20}, {gm_smooaouqmm8dj, 1}, {gm_shv4snn6f8hcr, 28}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplablvqji1bpu7_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s9indmpqvpug4, 57}};
const gm_tmpl_piece gm_tplb2gsdj8iioqj_p[] = {{gm_sa8k1i3b5phk8, 23}, {gm_stk9qd6rl9jdj, 20}, {gm_sljdair45oqft, 30}};
const gm_tmpl_piece gm_tplb52vln6fobrq_p[] = {{gm_sqin9fcebg38h, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplbh7305mc9stu_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s33ft5ck7snhl, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplbj3gvifc61li_p[] = {{gm_svdi2pk0uienp, 44}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplbk128im3qlnl_p[] = {{gm_sc4t0u3ku1fbu, 22}, {gm_so514oj5nbhcu, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplbr0fi0201tmv_p[] = {{gm_sluvntf7gk99f, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplcn6c0fsph4j2_p[] = {{gm_sm7cboss659pv, 50}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpld1hhk0kef14l_p[] = {{gm_scp8gj1kjauec, 28}, {gm_slm25hfg2udo4, 7}};
const gm_tmpl_piece gm_tpld5inhq0v5s9r_p[] = {{gm_sr2kfei26cj64, 17}, {gm_s9mgt1mkhtf42, 5}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpldm0f92v61rgi_p[] = {{gm_scavc1uf2hs8l, 6}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpldn8tr7ddtik6_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_s0ucactj6hj0a, 3}};
const gm_tmpl_piece gm_tpldqjt9kdk4ntt_p[] = {{gm_siamquc19uikr, 1}, {gm_sao4mumvadoct, 3}};
const gm_tmpl_piece gm_tpldt4nur6h705h_p[] = {{gm_s0m3gh47554ab, 5}, {gm_sfdbfrv46lihd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tple2rp5rj93mkj_p[] = {{gm_sjvb17co9jlff, 14}, {gm_se7oqjo2sonp9, 8}};
const gm_tmpl_piece gm_tple4r1aumd134l_p[] = {{gm_siamquc19uikr, 1}, {gm_sveol5dvm5sd7, 19}};
const gm_tmpl_piece gm_tple75bobdc6q0g_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sl3q52ep6aa53, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tple87ca4est7gh_p[] = {{gm_su28d8kir9fan, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplend28usp6tsd_p[] = {{gm_svpdinmqvv7hk, 11}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplf3e41f3siie3_p[] = {{gm_su6oav9vpqcnu, 16}, {gm_sbdfikdtgvq9q, 27}, {gm_sprj2pveuq1p8, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplf48rihumtlpr_p[] = {{gm_snku1611u1u7p, 8}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplf5ru0la4s49h_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_so514oj5nbhcu, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplf9434bnahqi1_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_ss558hlhv1kah, 30}};
const gm_tmpl_piece gm_tplfcj32ttpsd6a_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s4tgvb7s2dbuj, 19}, {gm_shp2btrg6e14g, 28}};
const gm_tmpl_piece gm_tplfeqb8rpdovoi_p[] = {{gm_sm732n1u78vvc, 15}, {gm_s1asl1e1tvb0k, 1}, {gm_spm4139orpkvm, 9}, {gm_smooaouqmm8dj, 1}, {gm_sg5gdnrith2i6, 2}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplfjobpnodgc6e_p[] = {{gm_siamquc19uikr, 1}, {gm_sequ7jfvtub5t, 9}, {gm_s3p0rbs9hc3lg, 1}, {gm_snenkhfev166s, 2}, {gm_sr4qbrk6tlgaa, 0}, {gm_ssqifgr2icd6s, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplfvv1qe6os0le_p[] = {{gm_s6khfdbr5aof9, 33}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplggnuionimjk9_p[] = {{gm_s6u49d04cqlg1, 16}, {gm_s33h2lce46bnm, 8}, {gm_s4acc6d5101lp, 44}};
const gm_tmpl_piece gm_tplgism5t1v67p6_p[] = {{gm_s60adpphft7s5, 4}, {gm_scs1evojsik8q, 3}, {gm_snukl6jqep6jf, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplh7231rl9trm2_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s41047ga9d9tq, 25}, {gm_sg5gdnrith2i6, 2}, {gm_s87isqt5t284q, 8}};
const gm_tmpl_piece gm_tplhghj93ore8u2_p[] = {{gm_sd5g4r2t5gcbk, 24}, {gm_svo0v47tsnb8b, 13}};
const gm_tmpl_piece gm_tplht122d0ji4km_p[] = {{gm_seqji52qmi3ea, 3}, {gm_sao4mumvadoct, 3}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpli2ivqo4qj5ok_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s32blj9c3tc60, 10}, {gm_sr4qbrk6tlgaa, 0}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpli4rfoi75onhj_p[] = {{gm_so91sclkgrupd, 32}, {gm_sueo2nge7h013, 13}, {gm_ss8vfi8kj31rc, 5}};
const gm_tmpl_piece gm_tpli7hldrrhg7sr_p[] = {{gm_s4dgh055v8im1, 42}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplicuqpjvsak60_p[] = {{gm_sdak0upmjiivc, 14}, {gm_s1gm12po6spua, 17}, {gm_sfknvqdnjah7l, 17}, {gm_si68mvbt2sjam, 18}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpljp2husef3b2l_p[] = {{gm_sekmurq2ua2sf, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpljpjg7sv41er0_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sdg7s5c89ve6u, 63}};
const gm_tmpl_piece gm_tplk1dctbs79mmk_p[] = {{gm_spffvcegd6os6, 5}, {gm_s5el4up5fp2qc, 44}, {gm_scq06n33arhgv, 4}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplk5o80h990o81_p[] = {{gm_sihb07k8fk2nc, 34}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplk5t5jhqqvnff_p[] = {{gm_se09jntm6upln, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplkg3pomogcrsa_p[] = {{gm_sdhlphf1ucpbo, 17}, {gm_sg5gdnrith2i6, 2}, {gm_s0m0qaokk51g0, 3}, {gm_spdkbvjffkg4b, 10}, {gm_sg5gdnrith2i6, 2}, {gm_s0m0qaokk51g0, 3}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplknu1chv781cc_p[] = {{gm_s36bsep98mdo7, 25}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpllhakq7glhf9r_p[] = {{gm_se13jtcddmk0l, 2}, {gm_s72c6fd4d79tp, 12}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpllp752obmvr55_p[] = {{gm_snf9ak4s55usv, 17}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplm7tetbq1snr9_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s1vcu5tk6vbma, 66}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplmm5mgnjalbfr_p[] = {{gm_sl628i1qguhss, 12}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpln4hlddpv31vi_p[] = {{gm_shpgcu8us1vm6, 10}, {gm_sao4mumvadoct, 3}, {gm_st5ngsmk07040, 7}, {gm_sfm8ps2e26dh1, 2}};
const gm_tmpl_piece gm_tpln94s9is0j4f3_p[] = {{gm_slpjnnki5g0r0, 24}, {gm_s5t8djk5cpdau, 20}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplncm14tpa4cdg_p[] = {{gm_snb1pvju20aqn, 6}, {gm_s3p65h6c1goi8, 7}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplngsd5kcuu6fv_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_slgmqgkioa4u6, 2}};
const gm_tmpl_piece gm_tplnnqg0hvtcqac_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_srjkl5qvdutgq, 4}};
const gm_tmpl_piece gm_tplno0m596p67h3_p[] = {{gm_skdo4nclevs6f, 49}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplo2fstigc8bcf_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_snqbh8eqcn135, 16}, {gm_spts1f8sg22km, 17}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplom6fga2t4kfv_p[] = {{gm_sio8t6i3tf974, 10}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplp21batijmilu_p[] = {{gm_snqnbq4qjgiud, 9}, {gm_sfkqvfksmp538, 14}, {gm_stc3e0j0moc2h, 4}, {gm_s9h0c99c5auht, 2}};
const gm_tmpl_piece gm_tplp98fsht4k706_p[] = {{gm_snf877edekrff, 10}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplpgeniqejbt43_p[] = {{gm_som0q53jqvjh3, 4}, {gm_sr4qbrk6tlgaa, 0}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplpqtqehhhq7oj_p[] = {{gm_sbvo1o52epaqq, 3}, {gm_skfks8nrdfdgv, 4}, {gm_s3pmm119d0kjq, 15}};
const gm_tmpl_piece gm_tplpvmvg9ce66cu_p[] = {{gm_s1f440st4mnkp, 1}, {gm_sie82oc0ua5dm, 2}};
const gm_tmpl_piece gm_tplqg9a6t74ffg7_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s39mljh669qgl, 1}, {gm_s3p0rbs9hc3lg, 1}};
const gm_tmpl_piece gm_tplqnau1elkkogs_p[] = {{gm_s8vthjuk0el8j, 62}, {gm_s24s9g8r9gc0v, 6}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplqp3jlt332oq5_p[] = {{gm_s2okn0skhqnvu, 31}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplqpg9790rv4ki_p[] = {{gm_sdle4vcf3dhti, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplqrfpl6ht82bm_p[] = {{gm_slcena1cf99lj, 23}, {gm_sma4mtg5oj0hu, 5}};
const gm_tmpl_piece gm_tplrcurrnquacuf_p[] = {{gm_sht1158338t3d, 10}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s2u7k18iev3v2, 3}, {gm_s2cuflhqkkuaq, 1}};
const gm_tmpl_piece gm_tplrevi9h2gqsrg_p[] = {{gm_sh364b0j6boh5, 13}, {gm_ssv5povjldd7c, 2}};
const gm_tmpl_piece gm_tplrkvt0j8tqlqg_p[] = {{gm_s4pk73sg6h8qk, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplrqgv2l0evbdg_p[] = {{gm_s6rbdi4l8b3ii, 17}, {gm_sqn4031c223rk, 12}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplrvl1hqu8hbkh_p[] = {{gm_smooaouqmm8dj, 1}, {gm_st52k2850n5r5, 4}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpls8vhh9grl4kc_p[] = {{gm_smveofvji3v9j, 26}, {gm_s728r94nhd6fa, 13}, {gm_s91vt5u8rghg3, 2}};
const gm_tmpl_piece gm_tplsa4s74k8e6ci_p[] = {{gm_sq9jk07jm2tgi, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplsb492k540eai_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_ssmuvuejgvj6b, 26}};
const gm_tmpl_piece gm_tplsh15opdodgmp_p[] = {{gm_smooaouqmm8dj, 1}, {gm_sl6b5b3hf34sr, 8}, {gm_sh1bhfq1aiqkg, 5}};
const gm_tmpl_piece gm_tplska2t1f86rr8_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sl1f8ibfoc1i1, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplso3hs27fd4l4_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_se08n5d1gngu7, 4}, {gm_sf4s1cqkb45ua, 11}, {gm_st2nn5u1qsdr0, 8}, {gm_ssr6vk8erbj18, 12}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplsrr2cfplv9ff_p[] = {{gm_s6899ib4u9fpt, 23}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplt1555ki49he5_p[] = {{gm_ss9rpos7stctm, 33}, {gm_sli291jkgotin, 30}};
const gm_tmpl_piece gm_tpltnu092iqmfdd_p[] = {{gm_slmeqnp27emg7, 8}, {gm_slnqcu8l15gll, 11}, {gm_sa8gjfvck9d40, 29}, {gm_slmnp81e6ev88, 9}, {gm_salbpgh5m2h5m, 14}, {gm_s63011l92pvfr, 39}, {gm_sa16a135q4am6, 12}, {gm_sl7pe4skltkbu, 8}, {gm_s31g9ftlb6lgj, 10}, {gm_saempncqkf91r, 2}};
const gm_tmpl_piece gm_tplu0ijdfgp8vs3_p[] = {{gm_squr90ahaf9ht, 12}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplucd2r10hh63v_p[] = {{gm_sccadmt684uri, 22}, {gm_sgc7crh43q9tj, 5}, {gm_srkbv7g2spehb, 32}};
const gm_tmpl_piece gm_tplv28pi7i8vk84_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sl3q52ep6aa53, 1}, {gm_ss7o0fh7vmtvb, 19}, {gm_sab0u2o0ip808, 39}, {gm_sl3q52ep6aa53, 1}, {gm_ss64a6836b0dg, 15}};
const gm_tmpl_piece gm_tplvkf7arb107q2_p[] = {{gm_s78naq2blbmbt, 31}, {gm_sp1784q48t8s2, 3}};
const gm_tmpl_piece gm_tplvl1jqbb33ag2_p[] = {{gm_suiq4ou0s86ho, 13}, {gm_sr4qbrk6tlgaa, 0}};
const gm_type gm_ty467d5cm1d5 = {.size = 4, .align = 4, .kind = GM_K_INT, .bits = 32, .is_signed = false};
const gm_type gm_ty467d5cm1d5;
const gm_type gm_tyehhdtpeti1 = {.size = 1, .align = 1, .name = "Flavor", .kind = GM_K_UNION, .nvariants = 4, .variants = gm_tyehhdtpeti1_v, .tag_offset = 0, .payload_offset = 0, .tag_size = 1, .bits = 8, .tag_signed = false};
const gm_type gm_tyehhdtpeti1;
const gm_type gm_tyg63o53ar52 = {.size = 12, .align = 4, .name = "Builtin", .kind = GM_K_UNION, .nvariants = 91, .variants = gm_tyg63o53ar52_v, .tag_offset = 0, .payload_offset = 4, .tag_size = 1, .bits = 8, .tag_signed = false};
const gm_type gm_tyg63o53ar52;
const gm_type gm_tyqqajgod2bb = {.size = 8, .align = 8, .kind = GM_K_FLOAT, .bits = 64};
const gm_type gm_tyqqajgod2bb;
const gm_variant gm_tybqb4gb1d92_v[] = {{"Add", 0, &gm_tyehhdtpeti1}, {"Sub", 1, &gm_tyehhdtpeti1}, {"Mul", 2, &gm_tyehhdtpeti1}, {"Shl", 3, &gm_tyehhdtpeti1}, {"Div", 4, NULL}, {"Rem", 5, NULL}, {"Shr", 6, NULL}, {"BitAnd", 7, NULL}, {"BitOr", 8, NULL}, {"BitXor", 9, NULL}, {"Lt", 10, NULL}, {"Le", 11, NULL}, {"Gt", 12, NULL}, {"Ge", 13, NULL}};
const gm_variant gm_tysgeom7733j_v[] = {{"None", 0, NULL}, {"Some", 1, NULL}, {"Ok", 2, NULL}, {"Err", 3, NULL}};
const uint32_t gm_tpl0e4rd6ag9tqa_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl0elencma14kh_i[] = {0u};
const uint32_t gm_tpl0p9msdiklpek_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl0scna75sco5f_i[] = {0u, 1u};
const uint32_t gm_tpl0stjtt2gdn50_i[] = {0u};
const uint32_t gm_tpl10tenob4hk5k_i[] = {0u, 1u};
const uint32_t gm_tpl128vde47jcsu_i[] = {0u};
const uint32_t gm_tpl1blafg62e77e_i[] = {0u, 1u};
const uint32_t gm_tpl1hek9uhvdtmo_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl1nqa0en23gvp_i[] = {0u};
const uint32_t gm_tpl29pahnav2feq_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl2a8tmpvk11vt_i[] = {0u, 1u};
const uint32_t gm_tpl2n21e2pibb33_i[] = {0u, 1u};
const uint32_t gm_tpl2od99j0nh2ah_i[] = {0u};
const uint32_t gm_tpl32o7ct8vibbi_i[] = {0u};
const uint32_t gm_tpl34tavcs9635o_i[] = {0u, 1u};
const uint32_t gm_tpl3cldid2v21cr_i[] = {0u, 1u};
const uint32_t gm_tpl3jlrgt0cfgj3_i[] = {0u};
const uint32_t gm_tpl3qt6ss8l9cgf_i[] = {0u};
const uint32_t gm_tpl46u099ch4aa2_i[] = {0u};
const uint32_t gm_tpl4bj6lgqq92ev_i[] = {0u, 1u};
const uint32_t gm_tpl4fsqp48pmnd1_i[] = {0u};
const uint32_t gm_tpl4j60geuv9mvj_i[] = {0u};
const uint32_t gm_tpl4sdckuvlf4dl_i[] = {0u};
const uint32_t gm_tpl500h9j75csqa_i[] = {0u};
const uint32_t gm_tpl5j4ccpkfjf0e_i[] = {0u};
const uint32_t gm_tpl5jb9rn2u95g6_i[] = {0u, 1u};
const uint32_t gm_tpl5jffirbo3a3v_i[] = {0u};
const uint32_t gm_tpl5m0ku1mi16i0_i[] = {0u, 1u};
const uint32_t gm_tpl5svfna5ij5ui_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl5vbp9fc0mpc1_i[] = {0u};
const uint32_t gm_tpl6186pbdul6ge_i[] = {0u, 1u};
const uint32_t gm_tpl6cs6ch4uvrua_i[] = {0u};
const uint32_t gm_tpl6ih523lg42o0_i[] = {0u, 1u};
const uint32_t gm_tpl72mtfkpkabvi_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl77hog51tnj6o_i[] = {0u};
const uint32_t gm_tpl7ll3166bkl17_i[] = {0u, 1u};
const uint32_t gm_tpl7ufg84gs1lc7_i[] = {0u, 1u};
const uint32_t gm_tpl82nt5tav1er7_i[] = {0u};
const uint32_t gm_tpl8qng452btr2a_i[] = {0u, 1u};
const uint32_t gm_tpl9jrfnomsrfk1_i[] = {0u, 1u};
const uint32_t gm_tpl9kqhb5r0uube_i[] = {0u};
const uint32_t gm_tpl9kt3nn7p3a92_i[] = {0u};
const uint32_t gm_tpla67mmq1id2h3_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tpla6bh7vggjpkn_i[] = {0u};
const uint32_t gm_tplai4t67ppan77_i[] = {0u};
const uint32_t gm_tplalu8vhij0mma_i[] = {0u};
const uint32_t gm_tplau4cbc1piuvn_i[] = {0u, 1u, 2u};
const uint32_t gm_tplav4294nbj9c7_i[] = {0u};
const uint32_t gm_tplb043ibme104j_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tplbo3vrh9egnst_i[] = {0u, 1u};
const uint32_t gm_tplbu8sthucqj1b_i[] = {0u};
const uint32_t gm_tplc0jhs849b438_i[] = {0u};
const uint32_t gm_tplc1tlvqjnir84_i[] = {0u};
const uint32_t gm_tplceihv99elj2t_i[] = {0u, 1u};
const uint32_t gm_tplcodktjps2a5r_i[] = {0u, 1u};
const uint32_t gm_tplcouqld11oeil_i[] = {0u};
const uint32_t gm_tplcttkqubjcaqf_i[] = {0u};
const uint32_t gm_tplcu2s09ea4ipp_i[] = {0u, 1u, 2u};
const uint32_t gm_tplcum50jbi7oqd_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpld76me7t4lkag_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tpld8p6jllbv5ar_i[] = {0u, 1u};
const uint32_t gm_tpld9ts015fint3_i[] = {0u};
const uint32_t gm_tple7i0r0sg6sjs_i[] = {0u};
const uint32_t gm_tple87ca4est7gh_i[] = {0u};
const uint32_t gm_tplepdvp8ofjal7_i[] = {0u};
const uint32_t gm_tples1m1m9iv6b0_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplf0gekbh2mtku_i[] = {0u};
const uint32_t gm_tplf9jp9gfh0eik_i[] = {0u};
const uint32_t gm_tplft0ecs37svcn_i[] = {0u, 1u};
const uint32_t gm_tplg33trjjbevq2_i[] = {0u};
const uint32_t gm_tplh6c513o0038j_i[] = {0u};
const uint32_t gm_tplhakpdnmel75a_i[] = {0u};
const uint32_t gm_tplhciekfbsqng7_i[] = {0u};
const uint32_t gm_tplhdf2rggj8gn6_i[] = {0u, 1u};
const uint32_t gm_tplhkjcpttbsqt0_i[] = {0u};
const uint32_t gm_tplhos3sjrj7v9v_i[] = {0u};
const uint32_t gm_tpli2ivqo4qj5ok_i[] = {0u, 1u, 2u};
const uint32_t gm_tpli2qk88n6tll4_i[] = {0u};
const uint32_t gm_tpli5qk7ba3cmgh_i[] = {0u, 1u, 2u};
const uint32_t gm_tplidcjkf79g8le_i[] = {0u};
const uint32_t gm_tplikisll89mgrm_i[] = {0u};
const uint32_t gm_tplim7pg0q4u4tg_i[] = {0u};
const uint32_t gm_tplir6i0jod9ogg_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplivip1s1762gt_i[] = {0u};
const uint32_t gm_tpljbuiab632ij7_i[] = {0u, 1u, 2u};
const uint32_t gm_tpljt2av4h7c132_i[] = {0u};
const uint32_t gm_tplkv0rjh54m5gn_i[] = {0u};
const uint32_t gm_tpll487d6t52m4g_i[] = {0u};
const uint32_t gm_tpllhakq7glhf9r_i[] = {0u, 1u};
const uint32_t gm_tpllnpq25q3a5a4_i[] = {0u, 1u};
const uint32_t gm_tplm3a458dq976v_i[] = {0u};
const uint32_t gm_tplm61d8mlvmepm_i[] = {0u};
const uint32_t gm_tplm9hj31tk9ip4_i[] = {0u};
const uint32_t gm_tplmjp2t6uo60tb_i[] = {0u, 1u};
const uint32_t gm_tpln7alt1hrab2m_i[] = {0u, 1u, 2u};
const uint32_t gm_tplnnqg0hvtcqac_i[] = {0u};
const uint32_t gm_tplntci9ovg2hdj_i[] = {0u};
const uint32_t gm_tplo2fstigc8bcf_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplo867268s51oj_i[] = {0u};
const uint32_t gm_tplod1bbc3c9s5j_i[] = {0u, 1u, 2u};
const uint32_t gm_tploh8l9phm91d3_i[] = {0u};
const uint32_t gm_tplp4f8nloo6fdo_i[] = {0u};
const uint32_t gm_tplp93m8c6u3nrp_i[] = {0u, 1u};
const uint32_t gm_tplpe5hifub5ms7_i[] = {0u, 1u, 2u};
const uint32_t gm_tplpjjba8pqbhe2_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplpkvu14cg936d_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplpntqck8i8f5b_i[] = {0u};
const uint32_t gm_tplq11qqgpg1tv1_i[] = {0u, 1u, 2u};
const uint32_t gm_tplq75gqr5tvlmd_i[] = {0u, 1u};
const uint32_t gm_tplqstpsk3jkk1c_i[] = {0u};
const uint32_t gm_tplr8vkqgn7raqo_i[] = {0u, 1u};
const uint32_t gm_tplrodjuj3fgmsa_i[] = {0u, 1u};
const uint32_t gm_tplrsdjn4cifhr9_i[] = {0u};
const uint32_t gm_tpls2ou5a11vcn7_i[] = {0u, 1u};
const uint32_t gm_tpls8octb03drbp_i[] = {0u};
const uint32_t gm_tplsa4s74k8e6ci_i[] = {0u};
const uint32_t gm_tplsc9pqkp31v7e_i[] = {0u};
const uint32_t gm_tplsgvij0kno35k_i[] = {0u, 1u};
const uint32_t gm_tplsnlr78cvfrao_i[] = {0u};
const uint32_t gm_tplt320ru9bfpdd_i[] = {0u};
const uint32_t gm_tplteu0ijrjjsvv_i[] = {0u};
const uint32_t gm_tpltnckk4rc73ud_i[] = {0u};
const uint32_t gm_tplu03n8r1ga123_i[] = {0u};
const uint32_t gm_tplu49icuspir05_i[] = {0u, 1u};
const uint32_t gm_tpludt9aee4n14r_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplujvihvrjm2o2_i[] = {0u, 1u};
const uint32_t gm_tplv8s8fgl2lggu_i[] = {0u};
const uint32_t gm_tplvp8cbldhvmbl_i[] = {0u, 1u};
const uint32_t gm_tplvqpq1chrhvno_i[] = {0u};
const uint8_t gm_c0nmflsjn73[33] __attribute__((aligned(1))) = {109,105,110,32,109,105,110,105,109,117,109,32,115,109,97,108,108,101,115,116,32,108,101,97,115,116,32,108,111,119,101,115,116};
const uint8_t gm_c0nre4icjau[1] __attribute__((aligned(1))) = {98};
const uint8_t gm_c0ocv2md26k[9] __attribute__((aligned(1))) = {101,120,112,101,99,116,95,101,113};
const uint8_t gm_c17dijich2j[83] __attribute__((aligned(1))) = {97,32,116,101,115,116,32,116,104,97,116,32,99,104,101,99,107,115,32,110,111,116,104,105,110,103,58,32,105,116,32,104,97,115,32,110,111,32,96,101,120,112,101,99,116,96,32,97,110,100,32,99,97,108,108,115,32,110,111,116,104,105,110,103,32,116,104,97,116,32,99,111,117,108,100,32,102,97,105,108,32,105,116};
const uint8_t gm_c1gqp1l9f93[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,114,97,112,95,110,117,108,108};
const uint8_t gm_c20odh0sdt2[15] __attribute__((aligned(1))) = {103,109,95,104,101,97,112,95,114,101,108,101,97,115,101};
const uint8_t gm_c27bjdl5csp[8] __attribute__((aligned(1))) = {103,109,95,109,107,100,105,114};
const uint8_t gm_c2aflp0e4uq[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,114,111,111,109};
const uint8_t gm_c2im5cngga6[7] __attribute__((aligned(1))) = {72,97,115,104,77,97,112};
const uint8_t gm_c2ipgotikt6[11] __attribute__((aligned(1))) = {103,109,95,114,117,110,95,109,97,105,110};
const uint8_t gm_c433keo1ggm[5] __attribute__((aligned(1))) = {117,115,105,122,101};
const uint8_t gm_c4d8od8j2iq[18] __attribute__((aligned(1))) = {105,100,101,110,116,105,99,97,108,45,98,114,97,110,99,104,101,115};
const uint8_t gm_c4ed3cksrg6[11] __attribute__((aligned(1))) = {114,111,116,97,116,101,95,108,101,102,116};
const uint8_t gm_c4h781n4rpp[19] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,116,97,116,105,99,95,100,101,115,99};
const uint8_t gm_c51kem98eiq[6] __attribute__((aligned(1))) = {115,119,105,116,99,104};
const uint8_t gm_c53qrtqpd07[8] __attribute__((aligned(1))) = {103,109,95,102,105,101,108,100};
const uint8_t gm_c5kknk2pfl1[10] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,109,101};
const uint8_t gm_c61qv5675vc[2] __attribute__((aligned(1))) = {45,103};
const uint8_t gm_c64sa63uljg[1] __attribute__((aligned(1))) = {104};
const uint8_t gm_c6fqpnlmjmc[1] __attribute__((aligned(8))) = {0};
const uint8_t gm_c6tree4ndtq[7] __attribute__((aligned(1))) = {99,104,101,99,107,101,100};
const uint8_t gm_c70jcg669ii[44] __attribute__((aligned(1))) = {97,108,115,111,32,112,114,105,110,116,32,116,104,101,32,111,117,116,112,117,116,32,111,102,32,116,104,101,32,116,101,115,116,115,32,116,104,97,116,32,112,97,115,115};
const uint8_t gm_c79qbqmpu02[32] __attribute__((aligned(1))) = {32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32};
const uint8_t gm_c7q4pcbii9j[9] __attribute__((aligned(1))) = {45,45,116,105,109,101,111,117,116};
const uint8_t gm_c98mgr654o2[10] __attribute__((aligned(1))) = {116,101,115,116,32,98,101,110,99,104};
const uint8_t gm_c9954nr2v1a[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,111,95,99,95,102,110};
const uint8_t gm_c9bq2l695cq[13] __attribute__((aligned(1))) = {115,101,108,101,99,116,95,110,116,104,95,98,121};
const uint8_t gm_cajq7m8gl2m[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,116,111,114,101,95,112,116,114};
const uint8_t gm_carv2m0e6dh[15] __attribute__((aligned(1))) = {103,109,95,115,99,114,97,116,99,104,95,103,114,111,119};
const uint8_t gm_cb0ipsu9omv[3] __attribute__((aligned(1))) = {109,97,120};
const uint8_t gm_cb42o9tqcp2[102] __attribute__((aligned(1))) = {116,104,101,32,97,100,100,114,101,115,115,32,111,102,32,97,32,108,111,99,97,108,44,32,115,117,99,104,32,97,115,32,97,32,108,111,111,112,32,118,97,114,105,97,98,108,101,32,111,114,32,97,32,112,97,116,116,101,114,110,32,98,105,110,100,105,110,103,44,32,107,101,112,116,32,119,104,101,114,101,32,105,116,32,111,117,116,108,105,118,101,115,32,116,104,101,32,108,111,99,97,108};
const uint8_t gm_cbi1ka67seh[10] __attribute__((aligned(1))) = {116,121,112,101,32,97,108,105,97,115};
const uint8_t gm_cbq5t0gc1dc[17] __attribute__((aligned(1))) = {103,109,95,102,114,97,109,101,95,111,118,101,114,102,108,111,119};
const uint8_t gm_cbrv3dl2a81[15] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,100,101,115,116,114,111,121};
const uint8_t gm_ccdrkf6s38f[12] __attribute__((aligned(1))) = {110,101,101,100,108,101,115,115,45,112,117,98};
const uint8_t gm_ccga4ogj2t8[20] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,108,115,95,99,97,112,115,95,108,101,110};
const uint8_t gm_cd7v519ep5g[29] __attribute__((aligned(1))) = {100,101,115,116,114,117,99,116,111,114,32,99,108,101,97,110,117,112,32,100,101,102,101,114,32,114,97,105,105};
const uint8_t gm_cdeh13viquh[4] __attribute__((aligned(1))) = {118,111,105,100};
const uint8_t gm_cdlukmnnhk2[5] __attribute__((aligned(1))) = {117,110,105,111,110};
const uint8_t gm_ce9kahcvfp7[1] __attribute__((aligned(8))) = {0};
const uint8_t gm_cel6p901dc1[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_cg98lutcd3q[4] __attribute__((aligned(1))) = {112,97,116,104};
const uint8_t gm_cgf671q5abp[24] __attribute__((aligned(1))) = {103,109,95,97,115,121,110,99,105,102,121,95,115,116,97,114,116,95,114,101,119,105,110,100};
const uint8_t gm_cgq7ggnu657[4] __attribute__((aligned(1))) = {108,105,110,116};
const uint8_t gm_cgvgpan28ho[14] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,99,97,108,108,111,99};
const uint8_t gm_ci1tl4jubja[3] __attribute__((aligned(1))) = {103,105,116};
const uint8_t gm_ciqrn504k8k[4] __attribute__((aligned(1))) = {102,105,108,101};
const uint8_t gm_cj9r9fkdnql[10] __attribute__((aligned(1))) = {103,109,95,102,115,95,115,101,101,107};
const uint8_t gm_cjcqap7qqvt[8] __attribute__((aligned(1))) = {102,117,110,99,116,105,111,110};
const uint8_t gm_cjgbo7pf7l2[12] __attribute__((aligned(1))) = {117,110,115,105,103,110,101,100,95,97,98,115};
const uint8_t gm_cjn30rfvho1[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,114,101,101};
const uint8_t gm_ckmag0qa3u4[24] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,116,111,109,105,99,95,115,116,111,114,101,95,112,116,114};
const uint8_t gm_cl2418bpicq[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,97,112,95,114,101,118,111,107,101};
const uint8_t gm_clcchfce70r[32] __attribute__((aligned(1))) = {48,49,50,51,52,53,54,55,56,57,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118};
const uint8_t gm_clhfr55otb3[18] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,115,116,97,116,105,115,116,105,99,115};
const uint8_t gm_clukgoosode[7] __attribute__((aligned(1))) = {103,109,95,100,105,114,115};
const uint8_t gm_cm0lj8jocl0[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,113,117,105,101,115,99,101};
const uint8_t gm_cm46qg9drac[14] __attribute__((aligned(1))) = {103,109,95,102,111,114,109,97,116,95,118,105,101,119};
const uint8_t gm_cm7k8v105sj[1] __attribute__((aligned(4))) = {0};
const uint8_t gm_cm9gvq5uria[7] __attribute__((aligned(1))) = {103,109,95,122,111,110,101};
const uint8_t gm_cmvbnb4kg1f[8] __attribute__((aligned(1))) = {97,32,110,117,109,98,101,114};
const uint8_t gm_cnbt0kfagfe[2] __attribute__((aligned(1))) = {117,115};
const uint8_t gm_cnkg4pj33ln[1] __attribute__((aligned(1))) = {66};
const uint8_t gm_cnp9jkm5cj5[9] __attribute__((aligned(1))) = {103,109,95,104,98,95,99,97,112};
const uint8_t gm_co12tk7qq1v[22] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,116,111,109,105,99,95,99,97,115,95,112,116,114};
const uint8_t gm_coeovpdckud[2] __attribute__((aligned(1))) = {105,102};
const uint8_t gm_cqq41hlun1j[5] __attribute__((aligned(1))) = {109,97,116,99,104};
const uint8_t gm_cr49p6dqbmc[6] __attribute__((aligned(1))) = {115,117,98,100,105,114};
const uint8_t gm_cr6pbl1t9dp[25] __attribute__((aligned(1))) = {110,101,101,100,108,101,115,115,45,105,110,100,101,120,45,99,111,110,118,101,114,115,105,111,110};
const uint8_t gm_crvhai9iag7[35] __attribute__((aligned(1))) = {99,104,101,99,107,32,98,117,105,108,100,32,114,117,110,32,116,101,115,116,32,98,101,110,99,104,32,108,105,110,116,32,102,105,120};
const uint8_t gm_ct08ni3bht0[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,102,105,95,115,121,110,99};
const uint8_t gm_ct1fm60hrci[4] __attribute__((aligned(1))) = {101,108,115,101};
const uint8_t gm_ctn7jon5qtm[26] __attribute__((aligned(1))) = {102,102,105,32,102,111,114,101,105,103,110,32,101,120,116,101,114,110,32,105,110,116,101,114,111,112};
const uint8_t gm_ctpnchchr9h[8] __attribute__((aligned(1))) = {119,97,115,109,116,105,109,101};
const uint8_t gm_ctrbvuj0v5h[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,108,101,97,114,95,97,117,120};
const uint8_t gm_cuh831l01nh[11] __attribute__((aligned(1))) = {115,116,97,114,116,115,95,119,105,116,104};
const uint8_t gm_s000up2l16pib[9] = "unary {}";
const uint8_t gm_s01k0p56k10gk[29] = "cannot cast `{}` to `{}`: {}";
const uint8_t gm_s02aodrl2fpra[12] = "cannot use ";
const uint8_t gm_s0b795193rvs2[7] = "` has ";
const uint8_t gm_s0cf8090s33vc[30] = "`pub` cannot be applied to {}";
const uint8_t gm_s0dhnude2n5fe[8] = "{} tag;";
const uint8_t gm_s0eudsv4chfi5[44] = "` has a single payload; use one sub-pattern";
const uint8_t gm_s0hcm1974rbe7[34] = "the parameter `{}` is given twice";
const uint8_t gm_s0k04b3r99uqd[10] = "#vec [{}]";
const uint8_t gm_s0kbj4moi16fu[16] = "lex_field_index";
const uint8_t gm_s0kf3vtbitlnb[58] = "a math vector's elements are integers or floats, not `{}`";
const uint8_t gm_s0s3f0v5p7674[27] = "((void *)(uintptr_t){}ULL)";
const uint8_t gm_s0t5omnh472sf[21] = "` has no doc comment";
const uint8_t gm_s0uoh0jkm28kv[24] = "{} gm_r; {}; return {};";
const uint8_t gm_s12b39d0rgdtc[56] = "`: it converts to either kind of function type (\302\24716.2)";
const uint8_t gm_s12o1r7qdgr7d[32] = "`{` or `=>` after the condition";
const uint8_t gm_s13jru0todls1[38] = "{} needs a concrete {} type, not `{}`";
const uint8_t gm_s19069udlvhni[9] = "ProcKill";
const uint8_t gm_s199bfpbr16jo[44] = "no enclosing loop or `with` is labeled `{}`";
const uint8_t gm_s1af5e7vkvjv9[8] = "block @";
const uint8_t gm_s1dtaqo1hke8j[40] = "    gm_safe_init_aux_table(gm_ta, {});\012";
const uint8_t gm_s1eo6mkdbgh2b[38] = "the effect `{}` has no operation `{}`";
const uint8_t gm_s1jkh3mpunvd6[64] = "`#{}` cannot precede an array type; only `#simd` and `#vec` can";
const uint8_t gm_s1lh34nabv9g2[5] = "--> ";
const uint8_t gm_s1m38bo3naic1[8] = "binding";
const uint8_t gm_s1o778dp7d59d[43] = "`{}` is private to the module `{}` (\302\2473.3)";
const uint8_t gm_s1p0thm43h6d6[21] = "method not found: {}";
const uint8_t gm_s1smed2pig5ts[35] = "unexpected whitespace character U+";
const uint8_t gm_s1vlc7kpvelfb[25] = "memmove(&F.ret, {}, {});";
const uint8_t gm_s21hldp50but8[3] = "su";
const uint8_t gm_s2470an4q44lj[25] = "std/collections/hash_map";
const uint8_t gm_s268n7l3tugli[6] = "{}@{}";
const uint8_t gm_s279prgpe3e6k[74] = "` convert with `.wrap(T)`, which keeps the low bits, or `.sat(T)` (\302\2476.6)";
const uint8_t gm_s283bs8hsleb3[9] = "let-else";
const uint8_t gm_s29avse796bo5[18] = "`{}` is a keyword";
const uint8_t gm_s2amdbjqrjj0r[19] = "(const gm_tmpl *)(";
const uint8_t gm_s2dog0ijtvmd2[32] = "unsupported lockfile version {}";
const uint8_t gm_s2ef11ime8o01[42] = "internal error: `@fiber` outside a clause";
const uint8_t gm_s2kvk8bnjk52t[12] = "gm_node *cx";
const uint8_t gm_s2lkj0o284c6i[105] = "`and` on an optional or a result chains another of its kind or a plain value, not a `bool`; this is `{}`";
const uint8_t gm_s2ogeh8fp9da3[12] = "GM_CONTINUE";
const uint8_t gm_s2sfjihvaabi3[9] = "{}.index";
const uint8_t gm_s2u7k18iev3v2[4] = "u, ";
const uint8_t gm_s32blj9c3tc60[11] = "((void *)&";
const uint8_t gm_s32rhj249n222[10] = "make_info";
const uint8_t gm_s36bsep98mdo7[26] = "gm_safe_atomic_store_ptr(";
const uint8_t gm_s38cjdjl7n99k[10] = "uint8_t p";
const uint8_t gm_s39jha51ulivf[27] = "__attribute__((noinline)) ";
const uint8_t gm_s3hb2q98sfsao[5] = "; }\012";
const uint8_t gm_s3jflb7gdk32k[32] = "unnecessary parentheses around ";
const uint8_t gm_s3qu37je1jc8f[46] = "` in [lint] (`gamma lint --rules` lists them)";
const uint8_t gm_s3ss0hcg1h7js[7] = " runs)";
const uint8_t gm_s3t2d4i4t34ct[74] = "the elements of a tuple iterated by `for` must have one type, but found `";
const uint8_t gm_s3tr540lff6s6[11] = "unit_value";
const uint8_t gm_s418vrbemh247[49] = "a string pattern needs a `string`, but this is `";
const uint8_t gm_s41uc8v0dkl4a[15] = "), tb = GM_LD(";
const uint8_t gm_s463po27vtmnn[15] = "-ffreestanding";
const uint8_t gm_s46ki8g7j9f6v[6] = "({}) ";
const uint8_t gm_s47db08p2n3lj[3] = "+[";
const uint8_t gm_s48hq6ubqo1rd[10] = "{} a[{}];";
const uint8_t gm_s48vlq6lddb8m[29] = " __attribute__((vector_size(";
const uint8_t gm_s4d5pv75sd90c[5] = "`)\012\012";
const uint8_t gm_s4g35ls4ma80g[13] = "gamma.toml: ";
const uint8_t gm_s4gvifbueprbp[17] = "static uint64_t ";
const uint8_t gm_s4hf5j4eu72mv[66] = "invalid unicode escape: expected `}` after the hexadecimal digits";
const uint8_t gm_s4lmdtjb9rnah[70] = "`continue` finishes the clause with `()`, but the operation returns `";
const uint8_t gm_s4m4ttv1faeb1[175] = "`{}(\342\200\246)` is an iterator, not a value: it cannot be passed for a parameter of type `{}`; run it with `for x in {}(\342\200\246)`, or gather its values with `collect({}(\342\200\246))` (\302\24713.5)";
const uint8_t gm_s50dsa6gnckl9[27] = ")` makes a `#soa` slice; `";
const uint8_t gm_s50nhpl9b11lk[21] = "unterminated \" quote";
const uint8_t gm_s527dqlmmaier[6] = ":help";
const uint8_t gm_s52bclt1m0fbl[76] = "    {{ void *p = (uint8_t *){} + {}; memcpy(gm_g{} + {}, &p, sizeof p); }}\012";
const uint8_t gm_s55ccd7do7rbs[11] = "InOptional";
const uint8_t gm_s57ct9vc6npm4[7] = ", gm_l";
const uint8_t gm_s592b618tctb1[15] = "layout of `{}`";
const uint8_t gm_s5am6q24h0f63[11] = "gm_sptr ev";
const uint8_t gm_s5bj0g5l66kjo[43] = "bool evok = gm_env_var((const uint8_t *)np";
const uint8_t gm_s5cbc2v9e254r[37] = "({})((({}){} & {}) | (({}){} & ~{}))";
const uint8_t gm_s5cfou479ljhn[29] = "compiler/check/array_ctor.gm";
const uint8_t gm_s5cic055ustnv[28] = "expected a time as HH:MM:SS";
const uint8_t gm_s5f9u0o3duhns[13] = "empty-branch";
const uint8_t gm_s5gkjub7hejc1[9] = "gm_cont ";
const uint8_t gm_s5rqsv8c71bds[11] = "{\"edits\":[";
const uint8_t gm_s5vakuk6ui4kj[9] = "untyped ";
const uint8_t gm_s5ve9r6iab8ga[26] = "`: unknown architecture `";
const uint8_t gm_s5veo86cvpdae[86] = "an array can be indexed only by an enum, and `{}` has a variant with a payload (`{}`)";
const uint8_t gm_s61i2o7ldibjh[35] = " is not exactly representable as `";
const uint8_t gm_s61jd5hctkcmt[38] = "static void gm_ginit{}(void) {{\012{}}}\012";
const uint8_t gm_s63e7t279sbjq[47] = "call through an invalid function pointer {:#x}";
const uint8_t gm_s64fvfprf3827[63] = "static int gm_xt{}(gm_node *cx) {{ (void)cx; {}; return 0; }}\012";
const uint8_t gm_s6cmbp3c9g09j[61] = "float literal patterns are not allowed; compare with a guard";
const uint8_t gm_s6g2mpli2mu72[11] = "gm_closure";
const uint8_t gm_s6k4mmivia1qn[65] = "`@variants` needs a concrete enum type, not the type parameter `";
const uint8_t gm_s6mmuahmmssv6[17] = "` has no payload";
const uint8_t gm_s6oom4f88nlt6[27] = "this frees the storage of ";
const uint8_t gm_s6pgabt9io52p[132] = "the package contains the symbolic link `{}` -> `{}`, which points outside the package; links must stay inside the package directory";
const uint8_t gm_s6rj805fm39qm[65] = "`{}` is an effect set, not a type; use it after `needs` (\302\24716.6)";
const uint8_t gm_s6vghnf0vdf2t[51] = "    gm_cover_init({}, argc > 2 \077 argv[2] : NULL);\012";
const uint8_t gm_s70j71mp70pdq[14] = ")pn->clauses[";
const uint8_t gm_s71f9mnst8dn2[58] = "    GM_ST(uint32_t, (uint8_t *)&{} + {}, (uint32_t)ts{});";
const uint8_t gm_s76ekntop342o[8] = "MaskAny";
const uint8_t gm_s783a88c5t0ve[67] = "unknown type `{}`: integer types are at most 128 bits wide (\302\2475.2)";
const uint8_t gm_s7an5gtrdgen2[14] = "1 placeholder";
const uint8_t gm_s7b8bvi5kqaqt[7] = ": type";
const uint8_t gm_s7ed59qo09cfg[41] = "slicing a many-pointer needs both bounds";
const uint8_t gm_s7fdjhp9ga5oo[8] = "gm_xe{}";
const uint8_t gm_s7m3rbk4l87ah[15] = "NetSetTimeouts";
const uint8_t gm_s7mfvroqmll1f[3] = "{ ";
const uint8_t gm_s7qcnd652ae6d[25] = "static const gm_variant ";
const uint8_t gm_s7vsglhtothlr[3] = "an";
const uint8_t gm_s816n04ro16nc[48] = "this `else` holds only an `if`: write `else if`";
const uint8_t gm_s81csu1l86dmv[52] = "a `#global` needs a type: `#global name: T = value`";
const uint8_t gm_s81l5nfn343vd[49] = "expected `;` or `{}` after the element, found {}";
const uint8_t gm_s82t513eteqi5[8] = "enum {}";
const uint8_t gm_s83ogp76air6q[58] = "gm_trap(\"an exit left a deferred statement (\302\2478.8)\", {});";
const uint8_t gm_s86kdga2ul6h4[9] = "net_send";
const uint8_t gm_s87p55h1isc6m[6] = "gm_xe";
const uint8_t gm_s89gtqa9dnss0[35] = "`: it would hide the declaration `";
const uint8_t gm_s8d2alh114kri[15] = "pat-const : {}";
const uint8_t gm_s8do5bq6atbr2[188] = "this is U+{:04X}, which UTF-8 encodes in more than one byte, so no byte of UTF-8 text equals it; compare a decoded `u32` code point instead, or write `0x{:02x}` if the byte value is meant";
const uint8_t gm_s8g92mbmiiva2[48] = "an `@asm` clobber must be a compile-time string";
const uint8_t gm_s8hq2tm3h52ak[115] = "the bounds of this slicing are checked on every iteration of the loop: no comparison before it shows them in range";
const uint8_t gm_s8jclq8b6mi27[17] = " was called here";
const uint8_t gm_s8l22p9l388io[67] = "a fiber's argument must have a first-class type, not `{}` (\302\24714.6)";
const uint8_t gm_s8l7qb8s3942u[35] = "and a function type after the name";
const uint8_t gm_s8m12els4res5[26] = "the arguments of `.clamp`";
const uint8_t gm_s8o6lm1cn4eo5[3] = "fd";
const uint8_t gm_s8ps5ka0vnf6d[42] = "call through an invalid function pointer ";
const uint8_t gm_s8qkarceaerkr[22] = "` is not defined on `";
const uint8_t gm_s8tpbnbnrd7np[36] = "\012    ;\012    print(\"{}\\n\", __repl_v)\012";
const uint8_t gm_s8u62e7lr2m4s[13] = "let-tuple {}";
const uint8_t gm_s903nhsp8hiug[14] = "resolve_write";
const uint8_t gm_s92n4v7htp6pi[11] = "->clauses[";
const uint8_t gm_s96j6o9smoqdu[8] = "FnToPtr";
const uint8_t gm_s99clmuhr185q[115] = "    gm_sview vb = gm_safe_mem_view(gm_safe_val_load_ptr(b.p, b.c, b.c_len, 0), gm_safe_bytes(n, {}), NULL, 0, 0);\012";
const uint8_t gm_s9dh9d8gs6a16[9] = "block : ";
const uint8_t gm_s9dudft75oi1c[33] = "internal error: `{}` has no body";
const uint8_t gm_s9eqqrnq18n3l[31] = "`{}` in {} holds an empty path";
const uint8_t gm_s9gk1b0ve64mt[10] = "float pow";
const uint8_t gm_s9h8lp3gkedth[29] = "float builtin on a non-float";
const uint8_t gm_s9i2ld3a42lap[8] = "FsWrite";
const uint8_t gm_s9impgj2b5t1c[50] = "stack sizes through functions of the core library";
const uint8_t gm_s9k65bfq9n6l0[14] = "render_region";
const uint8_t gm_s9kgs0sqshjjc[52] = "this `return` is not needed: the function ends here";
const uint8_t gm_s9kou5ia9uri9[6] = "; } }";
const uint8_t gm_s9m6kd6gec368[14] = "    Removing ";
const uint8_t gm_s9n4tbq7h0urc[12] = "link_target";
const uint8_t gm_s9p37ubghllhn[64] = "` may be misaligned; copy the field to a local first (\302\2475.10.4)";
const uint8_t gm_s9plc49bpv339[46] = "a function has one `#tied` parameter (\302\24715.7)";
const uint8_t gm_s9qjpsba9cv0i[10] = "thread_op";
const uint8_t gm_s9rk6ipadg2pq[111] = "    { const void *mp = msg; uintptr_t ml = len; memcpy((uint8_t *)&m, &mp, sizeof mp); memcpy((uint8_t *)&m + ";
const uint8_t gm_s9sjpa1f1m1tr[24] = "a constant of this type";
const uint8_t gm_s9t6nopk40n6o[4] = "Arm";
const uint8_t gm_sa3k87epai61e[25] = "to close the parenthesis";
const uint8_t gm_sa5s0jools6a2[9] = "RandFill";
const uint8_t gm_sa6hsburhm4pn[9] = "write {}";
const uint8_t gm_sa7q2bqmn8lgb[9] = "subtract";
const uint8_t gm_sa9e77lq9q04p[16] = "caller_location";
const uint8_t gm_sadj3uigeodiu[29] = "type `{}` has no method `{}`";
const uint8_t gm_sagd3osht35og[13] = "freed memory";
const uint8_t gm_sahd19pngn4vn[14] = "tag_offset = ";
const uint8_t gm_sahim4484f9l7[3] = ".c";
const uint8_t gm_saiorleub0000[39] = "if (gm_safe_is_foreign({})) {}{}; else";
const uint8_t gm_sak3h3rlsvn4o[10] = "bool evok";
const uint8_t gm_sakd84ad205ot[4] = "x{}";
const uint8_t gm_salpeh0v5rqdf[8] = "shuffle";
const uint8_t gm_saq8ri2pmi7o5[19] = "parse_fn_type_only";
const uint8_t gm_sarnmielr3qeu[83] = "parameters of a type are always compile-time; declare them `N: T`, without `const`";
const uint8_t gm_sasea0sobfkrs[8] = "extern ";
const uint8_t gm_sat505mlqphna[26] = "invalid package version `";
const uint8_t gm_sauu2s1pbjqsh[11] = "the clause";
const uint8_t gm_sb21gep34rmm9[36] = "`{}` of dependency `{}` needs `git`";
const uint8_t gm_sb3sf0ef436fi[40] = "the body of this `with` never completes";
const uint8_t gm_sb5b70djeqhg8[16] = "` is a variable";
const uint8_t gm_sb5h01ig0b9oe[34] = "Asm {{ outputs: {}, inputs: {} }}";
const uint8_t gm_sb641udihu5hs[10] = "rand_fill";
const uint8_t gm_sb8b1gf0gtt49[43] = "(((unsigned __int128){}ULL << 64) | {}ULL)";
const uint8_t gm_sb8qu1qqed6pt[85] = "the rest parameter `{}` takes the remaining positional arguments; it cannot be named";
const uint8_t gm_sbbgtkch3q4n5[3] = " B";
const uint8_t gm_sbht6tj2u5vfl[8] = "runtime";
const uint8_t gm_sbjuojbqo51av[36] = "`bits` to this type at compile time";
const uint8_t gm_sbl7p8tv4j986[17] = " elements, not `";
const uint8_t gm_sblomia8fb3mu[20] = "<table>\012<thead><tr>";
const uint8_t gm_sbmtphtelgust[29] = "__attribute__((export_name(\"";
const uint8_t gm_sbo7m36i0vhb6[78] = "an enum's tag is the conversion `{}(e)` to its tag type (\302\2476.5), not a method";
const uint8_t gm_sbo8mn3eri83c[23] = "unwrap of error value ";
const uint8_t gm_sbqoiitqtfv75[11] = "reduce_min";
const uint8_t gm_sbtq9nj91tefv[10] = ", sizeof ";
const uint8_t gm_sbvadn8cpbom2[228] = "GM_NOINLINE {} {{\012    {} a; memset(&a, 0, sizeof a);\012    gm_safe_val_store_ptr(a.b, a.c, {}, 0, d);\012    GM_ST(uintptr_t, a.b + {}, (uintptr_t)(n));\012    if (gm_safe_ptr_tagged(code)) {}; else {};\012    return gm_unw.kind != 0;\012}}\012";
const uint8_t gm_sbvi33ihvufj1[20] = "((uint8_t *)gm_g{})";
const uint8_t gm_sc103i8mmkjaq[41] = "GM_ST({}, (uint8_t *)&{} + {} * {}, {});";
const uint8_t gm_sc1nadatuanhc[5] = "'\\0'";
const uint8_t gm_sc46nvblu52f3[18] = "remove the import";
const uint8_t gm_sc559v8etqgda[19] = ") __asm__(GM_SYM(\"";
const uint8_t gm_sc8m8o4i0jhrf[27] = "(int64_t)({}) >= -{}LL - 1";
const uint8_t gm_scai7a7ojvpjh[19] = "[package]\012name = \"";
const uint8_t gm_scc5n7285iivu[13] = "reference = ";
const uint8_t gm_scd1bb5dijnis[15] = "(w)` (\302\2475.6.2)";
const uint8_t gm_sces94jd5g5un[54] = "`[_]T(..x)` cannot infer the length to fill; write it";
const uint8_t gm_scgm14ju6d0p8[15] = "cannot negate ";
const uint8_t gm_scgvr0isof71e[9] = "__wasi__";
const uint8_t gm_scl6o9c83k1ou[23] = "((gm_sptr){(uintptr_t)";
const uint8_t gm_scllp0lpbljde[15] = "`pub(package)`";
const uint8_t gm_scobqq9qv6nnk[6] = "&#39;";
const uint8_t gm_scqqkvgm1j3cs[65] = "internal error: a lane operation on a value that is not a vector";
const uint8_t gm_scrnhm4ha22vj[18] = "` is indexed by `";
const uint8_t gm_scs3asa1395s7[6] = "{}e{}";
const uint8_t gm_scu5rtlf6n3dd[6] = "], r[";
const uint8_t gm_scul3jrbk8ki7[27] = "(void *)gm_safe_ptr_untag(";
const uint8_t gm_scvsibgrrt3sc[13] = "check_module";
const uint8_t gm_sd0ituivocm5s[56] = "a compile-time parameter needs a type: `const N: usize`";
const uint8_t gm_sd2a8ckkfb013[26] = "` contains the character ";
const uint8_t gm_sd2iiq8cuaks3[5] = "rotr";
const uint8_t gm_sd5giovmg2s7p[17] = "static int gm_xt";
const uint8_t gm_sdak0upmjiivc[15] = "gm_unw.kind = ";
const uint8_t gm_sdak257j1qgl8[6] = "cstr ";
const uint8_t gm_sdbtbup89cn84[19] = " needs a concrete ";
const uint8_t gm_sddniufplfkku[66] = "invalid memory access: write to read-only memory at address {:#x}";
const uint8_t gm_sdl70rjr9en4m[16] = "gamma: applied ";
const uint8_t gm_sdm98dp52j8ep[16] = "`{}` is a label";
const uint8_t gm_sdnh9sm5pppq1[40] = "expected a value, found the effect `{}`";
const uint8_t gm_sdq66cp51pg1r[11] = "the local ";
const uint8_t gm_sdubr1na84odv[12] = ".align = {}";
const uint8_t gm_se09jntm6upln[4] = "ccx";
const uint8_t gm_se0oi28sapu01[11] = "`, found `";
const uint8_t gm_se5r6p8tqdo82[31] = "the literal is too large for `";
const uint8_t gm_seajfhgtfmhv7[12] = "fs_open_dir";
const uint8_t gm_seak1jbr9qmd1[9] = "({})({})";
const uint8_t gm_sebk4v8jac58q[43] = "attribute `#{}` does not apply to a struct";
const uint8_t gm_seflbetisd1ui[3] = "kc";
const uint8_t gm_segm7or15hs5h[20] = "dynamicRegistration";
const uint8_t gm_sei6ib477d1ds[4] = "loc";
const uint8_t gm_selegotc7ki4q[11] = "({}){{{}}}";
const uint8_t gm_sennl2fjkcbdb[4] = "big";
const uint8_t gm_senuk3dngdds0[17] = "prefer-immutable";
const uint8_t gm_sepq106jdsjea[11] = "slice-part";
const uint8_t gm_seqap6hh2h8p5[5] = "<h2>";
const uint8_t gm_seqflfj3f0ftr[15] = "make_unchecked";
const uint8_t gm_serasf77ce9g3[52] = "a tuple must be either fully named or fully unnamed";
const uint8_t gm_sf51sbqtper4f[74] = "`{}` has no variant carrying `{}`, so the error cannot be lifted (\302\24710.6)";
const uint8_t gm_sf9b70aed3bu1[21] = "check bounds {} < {}";
const uint8_t gm_sfbj6mbrj7v0j[33] = "(void)gm_safe_stack_push(&F.fc_l";
const uint8_t gm_sfd64654t3mov[63] = "` is not a struct, enum or union, so it has no namespace for `";
const uint8_t gm_sfgthqb4e3p1i[21] = "gm_safe_to_c({}, {})";
const uint8_t gm_sfinup9etdjip[4] = "MiB";
const uint8_t gm_sfiqishktrbg2[27] = "to begin the foreign block";
const uint8_t gm_sfjrpo4i6b0at[24] = "compiler/pkg/support.gm";
const uint8_t gm_sfmhiir24r1j9[36] = "this pattern does not match every `";
const uint8_t gm_sfpdckbabsquc[18] = " *)(((uint8_t *)&";
const uint8_t gm_sfs5rrntfu3mi[25] = "a constant cannot hold `";
const uint8_t gm_sfu0in59pituf[62] = "a precision goes with floats, not with an integer base or `q`";
const uint8_t gm_sfurr787jvkcg[6] = ") <= ";
const uint8_t gm_sg0tidc1tpl0e[33] = "internal error: not an operation";
const uint8_t gm_sg8a1r64kvpgo[3] = "mk";
const uint8_t gm_sgd9tn7p5ihgk[10] = "Module {}";
const uint8_t gm_sge2cgjaklnf2[5] = "_$.@";
const uint8_t gm_sge6a56sqn6kj[21] = "    return na < nb;\012";
const uint8_t gm_sgemo27djo4kp[15] = "]; memcpy(a, &";
const uint8_t gm_sgfogrdt8f9ab[10] = "GM_FLOOR(";
const uint8_t gm_sgfqei77bsia8[4] = " < ";
const uint8_t gm_sggm36eg9tkga[10] = "=` needs ";
const uint8_t gm_sgim4levkdss9[78] = "if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == {}) {{";
const uint8_t gm_sgjkgsqdq34nu[37] = "the `with` that installs the handler";
const uint8_t gm_sgli4lbivdt1d[38] = "__attribute__((export_name(\"{}\"))) {}";
const uint8_t gm_sgls4l5hb5j8p[75] = "a spread needs a tuple, an array or a struct with visible fields, not `{}`";
const uint8_t gm_sgo00f0mafbnd[4] = "Max";
const uint8_t gm_sgovtffcl93pk[15] = "GM_PTR_TAG({})";
const uint8_t gm_sgq1v4nk059uv[10] = "this size";
const uint8_t gm_sgq6hvrcda4sp[37] = "`@{}` needs a pointer `^T`, not `{}`";
const uint8_t gm_sgs7af5k634cn[11] = "__mips64__";
const uint8_t gm_sgu3j1te831tl[24] = "`new` needs a directory";
const uint8_t gm_sguhoqhco0rfk[9] = "-pthread";
const uint8_t gm_sh0rig5lqi6l2[43] = "`@variants` takes an enum type, not `{}`{}";
const uint8_t gm_sh1emun6fmppt[4] = "fix";
const uint8_t gm_sh1scn6dg8mpr[14] = ")((__int128)(";
const uint8_t gm_sh43ha2gokssk[18] = "` has a variant `";
const uint8_t gm_sh5lbh5j6oqpf[36] = "{}{} {}({}) __asm__(GM_SYM(\"{}\"));\012";
const uint8_t gm_sh75rh8dk51gf[12] = ",\"message\":";
const uint8_t gm_sh80f3uu4sbhj[21] = "`: `resume k, value`";
const uint8_t gm_sh8houjk34evm[15] = "import cycle: ";
const uint8_t gm_shao7tho03fkj[17] = "gm_safe_to_c_fn(";
const uint8_t gm_shdnhcpvptc1q[5] = "str ";
const uint8_t gm_shg1pn1r3sjgi[13] = "gamma-bench-";
const uint8_t gm_shgjlb2nrn5fk[22] = "operation would block";
const uint8_t gm_shhrbleiv8o3j[14] = "__builtin_fma";
const uint8_t gm_shjpff93a0f25[7] = "CFLAGS";
const uint8_t gm_shmgu63rvoce3[36] = "a lane index is a `usize`, not `{}`";
const uint8_t gm_shq9t6lutffbf[4] = ".{}";
const uint8_t gm_shtpq02jgbn96[81] = "an array is filled by spreading the value over it: `..x`, not `fill: x` (\302\2477.11)";
const uint8_t gm_shtrdthev5fjn[14] = ", (uint8_t *)";
const uint8_t gm_shttb5kqse295[12] = "end of file";
const uint8_t gm_shu6vhibjovbk[18] = "this field access";
const uint8_t gm_si5g6i1g2t846[47] = "memset(&{}, 0, sizeof {}); memcpy({}, {}, {});";
const uint8_t gm_si698b9virvoh[7] = "{} {}\012";
const uint8_t gm_siaeuo6l48ehh[15] = "a `when` block";
const uint8_t gm_sic5vsema0r36[8] = "handler";
const uint8_t gm_sic6g350stk7h[21] = "cannot read CFLAGS: ";
const uint8_t gm_siddm9qkt382a[15] = " + (uintptr_t)";
const uint8_t gm_sif9movmkfkm2[17] = "InstanceDefault(";
const uint8_t gm_sifqqc9n3eem2[6] = "alloc";
const uint8_t gm_sii9tamh3vah6[32] = "` (`:help` lists the commands)\012";
const uint8_t gm_sil41urphp1ol[12] = "piece|{}|{}";
const uint8_t gm_sipfpcphbcub1[34] = "__asm__ volatile (\"\" : \"+r\"({}));";
const uint8_t gm_sipi0b0c6ms62[6] = "char ";
const uint8_t gm_sirpcjgkmlehr[8] = "newText";
const uint8_t gm_sisd1n433forg[52] = "invalid memory access: address {:#x} points into {}";
const uint8_t gm_sismsc98l6u4e[4] = "Xor";
const uint8_t gm_sisn94tbdoeof[65] = "this changes `{}`, a copy of `{}`, which does not see the change";
const uint8_t gm_sium1s93t7o1a[19] = "the assigned value";
const uint8_t gm_sivsapeh482sm[8] = "Convert";
const uint8_t gm_sj0e9fo4a625j[80] = "for (size_t i{} = 0; i{} < {}; i{}++) GM_ST({}, (uint8_t *)&{} + i{} * {}, {});";
const uint8_t gm_sj0ur1o7a5584[16] = " elements, but ";
const uint8_t gm_sj12hv62faph5[61] = "write `(\077E)!T`, its meaning before parentheses were required";
const uint8_t gm_sj3lfuqd4f1np[37] = "`#export` applies only to a function";
const uint8_t gm_sj718thiqudru[10] = "({} + {})";
const uint8_t gm_sj83d90uvga1k[8] = "{}.deps";
const uint8_t gm_sj8jqb9ocvhbk[18] = "    ((uint8_t *)&";
const uint8_t gm_sj97id02v9fh3[6] = "Chunk";
const uint8_t gm_sjcdr1cibbeq6[64] = "`\", file, line, col);\012    if (pn->kind == GM_NATIVE) {\012        ";
const uint8_t gm_sjcocjnsa7u7g[85] = "the value of this expression (of type `{}`) is unused; write `_ = \342\200\246` to discard it";
const uint8_t gm_sji4vvsvb44qu[19] = "` unwraps (\302\24710.3)";
const uint8_t gm_sjkbtepn8bqeb[24] = "  called from {} in {}\012";
const uint8_t gm_sjkh8tfs2ljr9[33] = "    {} tg = GM_LD({}, {} + {});\012";
const uint8_t gm_sjpml17j24nb4[64] = "invalid suffix `{}` for float literal; expected f16, f32 or f64";
const uint8_t gm_sjrtlfuv3os00[75] = "dependency `{}` needs a `path = \"\342\200\246\"`, a `git = \"\342\200\246\"` or a `url = \"\342\200\246\"`";
const uint8_t gm_sjshc9nnj97ck[14] = "heap_part_end";
const uint8_t gm_sjsv6e8j9nikr[7] = "fn({})";
const uint8_t gm_sk5vbnunk2sec[16] = "(const void *)(";
const uint8_t gm_sk7bri4eh56ps[17] = "if ({} == {}) {{";
const uint8_t gm_sk83con0mdsfe[6] = "tuple";
const uint8_t gm_sk8hc0njn930q[43] = "%{} is read where it is not written before";
const uint8_t gm_sk9at358cmauo[27] = ")-__builtin_convertvector(";
const uint8_t gm_ska00mcp5pgpq[53] = "`return` from a handler clause to a function literal";
const uint8_t gm_skfo9c0nr3nrd[50] = "`: its field `len` would hide the length, `a.len`";
const uint8_t gm_skjfb4faajq73[13] = ", (uint32_t)";
const uint8_t gm_skken1r6kdtb7[15] = "{} or {} => {}";
const uint8_t gm_skkog7g7r3edb[8] = "windows";
const uint8_t gm_skm9gd7ffroa4[7] = " = {0}";
const uint8_t gm_skme3gpq5egsp[40] = "invalid suffix `{}` for integer literal";
const uint8_t gm_skr6p9lfc5ftp[11] = "type alias";
const uint8_t gm_sksgae11pvk6p[2] = "\011";
const uint8_t gm_skt7g4v99o4j0[42] = "a local variable whose lifetime has ended";
const uint8_t gm_skuscavdu74bi[28] = "    gm_safe_ffi_frame gm_ff";
const uint8_t gm_skusvrbuvvp37[13] = "after `else`";
const uint8_t gm_sl1kcdemlk6n0[10] = "method_is";
const uint8_t gm_sl4ll6nrpr5rj[33] = "(*({} *)(((uint8_t *)&{}) + {}))";
const uint8_t gm_sl6nsu82ds641[44] = "unknown intrinsic `@{}` (\302\24720.3 lists them)";
const uint8_t gm_sl80cge5ts0aj[14] = "pub(package) ";
const uint8_t gm_sl815v6oegv7n[14] = "; memcpy(gm_g";
const uint8_t gm_slc3rjglch387[50] = "missing argument for the compile-time parameter `";
const uint8_t gm_sle8ns3533bst[16] = "gm_safe_memset(";
const uint8_t gm_slfddg7c1u1oc[62] = "cannot assign to `{}`: it is immutable (declare it with `:=`)";
const uint8_t gm_slfinpjh0406b[47] = "vectors are not ordered; compare lanes with `.";
const uint8_t gm_slg6o1a142s3f[44] = "{} {{\012    gm_frame_overflow({}, {}ull);\012}}\012";
const uint8_t gm_slgiebdce3332[8] = "</h{}>\012";
const uint8_t gm_slgu49nv3o8e7[12] = "    memcpy(";
const uint8_t gm_slmnp81e6ev88[10] = ", .env = ";
const uint8_t gm_sln5qir3tgi7j[10] = "FutexWake";
const uint8_t gm_slogf609ci4ki[19] = "write `const N: T`";
const uint8_t gm_slpi6dabivg2e[29] = "field `{}` is supplied twice";
const uint8_t gm_sm0f8bs4gd2ma[18] = "__atomic_fetch_or";
const uint8_t gm_sm34bm8ke9n7b[22] = "` for integer literal";
const uint8_t gm_sm5ffrmin8340[10] = "subdir = ";
const uint8_t gm_sm732n1u78vvc[16] = "    if (ta == (";
const uint8_t gm_sm922ui8k0oca[9] = ",\"line\":";
const uint8_t gm_smbfsgie9fgg4[4] = "Env";
const uint8_t gm_smhve5pq35drr[9] = "variants";
const uint8_t gm_smiaoqkobhu81[54] = "if ({} >= (uintptr_t)({})) gm_trap_index({}, {}, {});";
const uint8_t gm_smlcnjfj6t3mc[6] = "&amp;";
const uint8_t gm_smnkiec8dekcp[8] = "-target";
const uint8_t gm_smoi1nh7b1b6o[65] = "`@fiber` may be used only in the body of a `ctl` clause (\302\24714.6)";
const uint8_t gm_smp6ue9h98hbc[31] = ", argc > 2 \077 argv[2] : NULL);\012";
const uint8_t gm_smpb9qb8m3meo[7] = "check ";
const uint8_t gm_smsmo0f5ao530[10] = "fn-ref {}";
const uint8_t gm_smu66euo8vd0i[78] = "a compile-time value parameter is written `const N: T`, not `N :: T` (\302\24716.5)";
const uint8_t gm_smuct353cc4hq[5] = "] & ";
const uint8_t gm_sn0ug6ammghf0[8] = ".data, ";
const uint8_t gm_sn2e6t65fstoj[19] = "__SIZEOF_POINTER__";
const uint8_t gm_sn8c3ncqbb12q[8] = " != 0) ";
const uint8_t gm_sn8d077r4fgpq[26] = " __attribute__((packed)) ";
const uint8_t gm_snaq7hvenqsum[4] = "Rem";
const uint8_t gm_snfsrvfr6vnkt[8] = "elem = ";
const uint8_t gm_sngckqdbegtlc[26] = " is not an array or slice";
const uint8_t gm_snhamhc7ig6ce[25] = "<li><a href=\"#{}\"><code>";
const uint8_t gm_snhkhrbd8tjtf[45] = "range patterns match integers, but this is `";
const uint8_t gm_snhrhna1656s7[10] = "--search=";
const uint8_t gm_snku1611u1u7p[9] = "memmove(";
const uint8_t gm_snm19vfbec4q3[19] = "call perform {} {}";
const uint8_t gm_snmrruc88a739[10] = "inline {}";
const uint8_t gm_snpp5o7gj4ij7[10] = "vd{}[j{}]";
const uint8_t gm_snrk30ug2qmu2[8] = "freebsd";
const uint8_t gm_snsqui8o89u28[15] = "` with `using`";
const uint8_t gm_snstimc3n04u0[12] = "FsRemoveDir";
const uint8_t gm_snuadcbi5e786[15] = " lanes, like `";
const uint8_t gm_snvodad5t43r7[11] = ")) return ";
const uint8_t gm_so1m4qmhi2fvm[93] = "`{}` takes one value per element, so {} is not converted to it; spread it: `{}(..x)` (\302\2476.5)";
const uint8_t gm_so3bl4q7kp6gl[21] = "unknown import kind ";
const uint8_t gm_so8g4o8hee3cb[7] = "{}|{}|";
const uint8_t gm_so94vinsu4uib[50] = "vector {} of {} lanes with a slice of {} elements";
const uint8_t gm_so974fc87d9or[10] = " >> 32));";
const uint8_t gm_sob1n7uh7kpps[14] = "useless-defer";
const uint8_t gm_sobs7l750ifvi[21] = "(const void *)&{}[1]";
const uint8_t gm_sodg3e7aummvt[8] = "release";
const uint8_t gm_soeo46rfuspd5[32] = "` must be 64 hexadecimal digits";
const uint8_t gm_soi6iv1hnej40[13] = "loop {} : {}";
const uint8_t gm_solguqm0afvc4[44] = "cannot infer the result type of `!e` here{}";
const uint8_t gm_sonj11h81op8f[70] = "`and v => d` needs an optional or a result on its left, but this is `";
const uint8_t gm_sor8flejv9lfq[67] = "    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);\012";
const uint8_t gm_souep3pirutur[55] = "this `if` never completes: each of its branches leaves";
const uint8_t gm_sovlckpk2gctr[16] = "fold_const_args";
const uint8_t gm_sovuv2u21g5ui[53] = "`--brief` is plain text; it takes no `--format=html`";
const uint8_t gm_sp2a19d61vbe0[4] = ", \"";
const uint8_t gm_sp4skfj2bn2ut[7] = "` is `";
const uint8_t gm_sp4uhnkunj2cg[3] = "Gt";
const uint8_t gm_sp8h6qkr4b6hg[12] = "        {}\012";
const uint8_t gm_spbv5h8c0ukao[5] = "call";
const uint8_t gm_speqccsekfe3i[19] = "({} + ({}){} [{}])";
const uint8_t gm_spfleivdeduud[4] = "; `";
const uint8_t gm_sppcsr92ukfol[64] = "`#deprecated` takes an optional message: `#deprecated(\"use g\")`";
const uint8_t gm_sppdecfevt4e8[144] = "fibers (`with \342\200\246 on`) need a context switch, which the runtime has only for x86-64, AArch64, s390x, Arm and RISC-V; this freestanding target (";
const uint8_t gm_sppeomacjvkpm[7] = "punct ";
const uint8_t gm_spqlqjii789ln[57] = "internal error: a select of a value that is not a vector";
const uint8_t gm_spsbmlrti644m[11] = "<dt><code>";
const uint8_t gm_sq05ai6ts8qlk[17] = "(\342\200\246))` (\302\24713.5)";
const uint8_t gm_sq0s9qq0r5kj5[14] = "gm_cap_gm_g{}";
const uint8_t gm_sq1mn6f7h111r[3] = "_s";
const uint8_t gm_sq3r7vbcbs4ll[26] = "`package` must be a table";
const uint8_t gm_sq4jcg2uujqmj[16] = "` values, not `";
const uint8_t gm_sq7c24l9r5rti[118] = "a program for a freestanding target does not declare `main`; its entry points are its `#export`ed functions (\302\2473.7.1)";
const uint8_t gm_sq7tob97ji30g[590] = "GM_NOINLINE {} {{\012    gm_buf b = {{0}};\012    uint8_t sb[GM_VIEW_SCRATCH];\012    const void *d;\012    size_t n;\012    uint64_t dc = 0;\012    if (s) {{ gm_format_spec(&b, t, v, s); d = b.data; n = b.len; }} else n = gm_format_view(&b, sb, t, v, &d, &dc);\012    bool u = false;\012    if (n != 0) {{\012        gm_safe_frame_cap *mark = gm_safe_stack_top; gm_safe_frame_cap fc;\012        uint64_t ch = dc != 0 \077 dc : gm_safe_stack_push(&fc, (void *)d, n);\012        u = {}(code, env, cx, (gm_sptr){{(uintptr_t)d, ch}}, n);\012        gm_safe_stack_pop(mark);\012    }}\012    if (b.data) gm_buf_free(&b);\012    return u;\012}}\012";
const uint8_t gm_sq89uknu8mulu[8] = "a float";
const uint8_t gm_sq95m8isfa7vd[2] = "t";
const uint8_t gm_sq9org4qoda29[12] = "GM_PTR_ADD(";
const uint8_t gm_sqfu5kl4vat80[9] = "CpuCount";
const uint8_t gm_sqin9fcebg38h[7] = "unary ";
const uint8_t gm_sqkcsn1qihjbl[41] = "    uintptr_t na = GM_LD(uintptr_t, a + ";
const uint8_t gm_sqsb0jek355o9[17] = "a struct literal";
const uint8_t gm_sqsif66ul02r3[49] = "uint8_t gm_l{}[{}] __attribute__((aligned({})));";
const uint8_t gm_sqvepl1893o5g[3] = "))";
const uint8_t gm_sqviis18fpvj7[5] = "-tzf";
const uint8_t gm_sr0lbho386s8m[16] = "GM_LD({}, {}.b)";
const uint8_t gm_sr1lb1m0kmmrh[46] = "if ({} == 0) gm_trap(\"division by zero\", {});";
const uint8_t gm_sr6b2mblh2jam[223] = " {\012    gm_buf b = {0};\012    uint8_t sb[GM_VIEW_SCRATCH];\012    const void *d;\012    size_t n;\012    if (s) { gm_format_spec(&b, t, v, s); d = b.data; n = b.len; } else n = gm_format_view(&b, sb, t, v, &d);\012    bool u = n != 0 && ";
const uint8_t gm_srd5daqbo6ilc[58] = "` is not a symbol name: use letters, digits and `_ $ . @`";
const uint8_t gm_sre51cnt7pim3[35] = "static const gm_type {} = {{{}}};\012";
const uint8_t gm_srehvgd1sod2m[18] = "missing `version`";
const uint8_t gm_srf9bvvbf4gso[5] = "dupe";
const uint8_t gm_srfobl8913gvl[3] = "` ";
const uint8_t gm_srgstc3785gqh[21] = "(uint32_t *)fp{}.ptr";
const uint8_t gm_sri78umnjbra8[11] = "statements";
const uint8_t gm_srjb0lv60gms5[62] = "        gm_write_err(b.data, b.len);\012        return 1;\012    }\012";
const uint8_t gm_srkol0piugptj[14] = "template_text";
const uint8_t gm_srok3f5iht8q8[23] = "` (it does not define ";
const uint8_t gm_srqehfttj6ngk[4] = "Err";
const uint8_t gm_srsqg3jktvvh1[34] = ", which gamma.toml does not allow";
const uint8_t gm_sruk98mc5gf6c[44] = "values of type `{}` are not ordered (\302\2477.5)";
const uint8_t gm_srv4cua6q51nq[5] = "free";
const uint8_t gm_ss3kdmf5g7qmv[82] = "` is a symbol of this implementation's runtime, so it cannot be exported (\302\24723.5)";
const uint8_t gm_ss67f0gmfen1m[3] = "::";
const uint8_t gm_ss9d6rvgfqq53[13] = "pat-variant ";
const uint8_t gm_ssb6m4k22290v[17] = "` was not closed";
const uint8_t gm_sscmtmpbttmhb[93] = "invalid suffix `{}` for a binary or octal literal; only decimal and hexadecimal floats exist";
const uint8_t gm_sseb1k7dlt7ge[67] = "give it a function pointer type first: `p: ^fn(\342\200\246) = fn(\342\200\246) \342\200\246`";
const uint8_t gm_ssffver18si54[25] = "compiler/sema/ty_expr.gm";
const uint8_t gm_ssift49n290vj[5] = "we{}";
const uint8_t gm_ssj9ulrs1osk7[9] = "; if (nn";
const uint8_t gm_ssnbkpbck3vbo[22] = "` cannot convert to `";
const uint8_t gm_ssp208k4afn15[23] = "unknown import kind {}";
const uint8_t gm_ssvhg9e7o4lcq[32] = "` may be used after a call of `";
const uint8_t gm_st2nn5u1qsdr0[9] = "`, but `";
const uint8_t gm_st35tcurhvabs[31] = ", .kind = GM_DECL, .clauses = ";
const uint8_t gm_st372o27heg6u[57] = "if (!{}) gm_trap(\"integer conversion out of range\", {});";
const uint8_t gm_st4gqcsm35nph[90] = "invalid format spec `{{:{}}}`: expected `[[fill]align][+][#][0][width][.precision][kind]`";
const uint8_t gm_st863l6q1ue0t[22] = "`.bits` cannot read `";
const uint8_t gm_stbno5snno6c5[8] = "if : {}";
const uint8_t gm_stbrououb87po[51] = "an index must have an unsigned integer type, not `";
const uint8_t gm_stfd80s46313k[38] = "internal error: not a process service";
const uint8_t gm_stfm95vqmnfl4[14] = "{} :: {}(...)";
const uint8_t gm_stgra1esdnhlk[12] = "GM_PTR_TAG(";
const uint8_t gm_stjq3hbrk4g4r[4] = "tir";
const uint8_t gm_stkm2m8f3okk8[18] = "internal error: `";
const uint8_t gm_stl4dqpj6esk9[14] = "archive = {}\012";
const uint8_t gm_stlamkovo4l42[4] = "-MD";
const uint8_t gm_stmau395n74vu[86] = "` and has a variant carrying it, so lifting is ambiguous; handle the error explicitly";
const uint8_t gm_stocunr1upos5[9] = "({}->up)";
const uint8_t gm_stodagslb5k5b[7] = "u{}.{}";
const uint8_t gm_str25ikmmf65s[22] = "(int64_t)({}) <= {}LL";
const uint8_t gm_sts2e9lggtpr2[47] = "a float literal cannot have the integer type `";
const uint8_t gm_stt50isac07pf[46] = "` for float literal; expected f16, f32 or f64";
const uint8_t gm_su0gvqh5vvvlj[37] = "the package version must be a string";
const uint8_t gm_su0l53i30raa8[6] = "fn{}\012";
const uint8_t gm_su4j8ek23cevi[51] = "; install Binaryen or set WASM_OPT to its wasm-opt";
const uint8_t gm_su6ipjjrnjs7p[10] = "sys_write";
const uint8_t gm_suafpipqeom8q[7] = "gm_rt-";
const uint8_t gm_sub4382v1jjgm[9] = "))); /* ";
const uint8_t gm_suc2pvoh9ktdi[6] = "total";
const uint8_t gm_suevj69t71tjc[35] = "` does not exist in the repository";
const uint8_t gm_sufoqrq4onvgh[16] = "gm_ctl_perform(";
const uint8_t gm_suhl0206dfbdm[5] = "Proc";
const uint8_t gm_suod5ocif7o5v[5] = "save";
const uint8_t gm_suqchf5vh2hqp[5] = "inst";
const uint8_t gm_sv0fbf330lmcd[8] = "foreign";
const uint8_t gm_sv6aum92v93la[4] = "-O3";
const uint8_t gm_sv9jevi79t2fp[46] = ") gm_trap(\"integer conversion out of range\", ";
const uint8_t gm_sva00705rulm9[41] = "gm_safe_check_str_slice(sp{}, sn{}, {});";
const uint8_t gm_svbrm62b64ga9[11] = "closure {}";
const uint8_t gm_svfnjied40n2u[13] = "array length";
const uint8_t gm_svgaurqm99100[48] = "(__builtin_isfinite({}) && {} >= {} && {} < {})";
const uint8_t gm_sviu03g0f5s30[43] = "empty identifier segment in build metadata";
const uint8_t gm_svjpbs3o1on3v[183] = "an element that begins with `if`, `match`, a loop or a block ends at its `}` and takes no operators after it; to use its value, parenthesize it: `(if c { a } else { b }) + 1` (\302\2472.8)";
const uint8_t gm_svk3u470blc4u[9] = "{}: {}{}";
const uint8_t gm_svstbjrqdnepr[18] = "if (ts{} >= 0) {{";
const uint8_t gm_svth7kg659g2i[13] = ", 0, sizeof ";
const uint8_t gm_svtkcim3vundp[18] = "an operation name";
const uint8_t gm_svuqipdfg8jie[43] = "gm_safe_write({}, sp{}, sn{}, NULL, 0, 0);";
void *const gm_hl59qhlpefb8[] = {(void *)gm_f_for_body_06va7u3};
void *const gm_hl7d1ngb2j81[] = {(void *)gm_f_for_body_4t65pq2};
void *const gm_hl8de5ej964s[] = {(void *)gm_f_for_body_li1e9pi};
void *const gm_hl8ku8seu99d_sso7d0d[] = {(void *)gm_f_for_body_mmilfv4_sso7d0d};
void *const gm_hl9bmn1epi5r_sso7d0d[] = {(void *)gm_f_for_body_i0nupsh_sso7d0d};
void *const gm_hlah2egrpmbv[] = {(void *)gm_f_for_body_jhm4cip};
void *const gm_hlarg5d6lq9s_sso7d0d[] = {(void *)gm_f_for_body_q76qj5u_sso7d0d};
void *const gm_hlucu919n5n4[] = {(void *)gm_f_for_body_1avb45k};
