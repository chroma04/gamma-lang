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
typedef struct { const void *f0; uint8_t f1[8]; } gm_cduv4b53gs5_t;
typedef struct gm_csr3mh7spg80kh { uint32_t f0; uint32_t f1; _Bool f2; _Bool f3; _Bool f4; } gm_csr3mh7spg80kh;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { int16_t f0; uint8_t f1; uint8_t pe[1]; } gm_t407o7g9g56uv;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; uint32_t f1; uint8_t f2; uint8_t f3; uint8_t f4; uint8_t pe[1]; } gm_t5ogmjn0ml54c;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { int32_t f0; uint8_t f1; uint8_t f2; uint8_t pe[2]; } gm_teamvef8a65le;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t p3[1]; uint32_t f3; } gm_tglsobi2b8441;
typedef struct { int64_t f0; } gm_tm98ap4112hee;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
_Static_assert(sizeof(gm_csr3mh7spg80kh) == 12 && _Alignof(gm_csr3mh7spg80kh) == 4 && offsetof(gm_csr3mh7spg80kh, f0) == 0 && offsetof(gm_csr3mh7spg80kh, f1) == 4 && offsetof(gm_csr3mh7spg80kh, f2) == 8 && offsetof(gm_csr3mh7spg80kh, f3) == 9 && offsetof(gm_csr3mh7spg80kh, f4) == 10, "layout of `StringMetrics`");
typedef struct { gm_tglsobi2b8441 f0; uint8_t f1; uint8_t pe[3]; } gm_t1ndeq366i37e;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_b16_8 v1; } f1; } gm_t3ujhu6qph7de;
_Static_assert(sizeof(gm_t407o7g9g56uv) == 4 && _Alignof(gm_t407o7g9g56uv) == 2 && offsetof(gm_t407o7g9g56uv, f0) == 0 && offsetof(gm_t407o7g9g56uv, f1) == 2, "layout of `?i16`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
_Static_assert(sizeof(gm_t5ogmjn0ml54c) == 12 && _Alignof(gm_t5ogmjn0ml54c) == 4 && offsetof(gm_t5ogmjn0ml54c, f0) == 0 && offsetof(gm_t5ogmjn0ml54c, f1) == 4 && offsetof(gm_t5ogmjn0ml54c, f2) == 8 && offsetof(gm_t5ogmjn0ml54c, f3) == 9 && offsetof(gm_t5ogmjn0ml54c, f4) == 10, "layout of `StringMetrics`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_b16_8 v1; } f1; } gm_t5uv522f0p612;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
_Static_assert(sizeof(gm_teamvef8a65le) == 8 && _Alignof(gm_teamvef8a65le) == 4 && offsetof(gm_teamvef8a65le, f0) == 0 && offsetof(gm_teamvef8a65le, f1) == 4 && offsetof(gm_teamvef8a65le, f2) == 5, "layout of `Date`");
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tglsobi2b8441) == 8 && _Alignof(gm_tglsobi2b8441) == 4 && offsetof(gm_tglsobi2b8441, f0) == 0 && offsetof(gm_tglsobi2b8441, f1) == 1 && offsetof(gm_tglsobi2b8441, f2) == 2 && offsetof(gm_tglsobi2b8441, f3) == 4, "layout of `Time`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
_Static_assert(sizeof(gm_tm98ap4112hee) == 8 && _Alignof(gm_tm98ap4112hee) == 8 && offsetof(gm_tm98ap4112hee, f0) == 0, "layout of `File`");
typedef struct { gm_teamvef8a65le f0; uint8_t f1; uint8_t pe[3]; } gm_tmj88sb67iu07;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_t1ndeq366i37e) == 12 && _Alignof(gm_t1ndeq366i37e) == 4 && offsetof(gm_t1ndeq366i37e, f0) == 0 && offsetof(gm_t1ndeq366i37e, f1) == 8, "layout of `?Time`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbccvikg6b96e v0; gm_b16_8 v1; } f1; } gm_t26btp89ipqmq;
_Static_assert(sizeof(gm_t3ujhu6qph7de) == 24 && _Alignof(gm_t3ujhu6qph7de) == 8 && offsetof(gm_t3ujhu6qph7de, f0) == 0 && offsetof(gm_t3ujhu6qph7de, f1) == 8, "layout of `string!string`");
_Static_assert(sizeof(gm_t5uv522f0p612) == 24 && _Alignof(gm_t5uv522f0p612) == 8 && offsetof(gm_t5uv522f0p612, f0) == 0 && offsetof(gm_t5uv522f0p612, f1) == 8, "layout of `IoError![]u8`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { gm_tmj88sb67iu07 f0; gm_t1ndeq366i37e f1; gm_t407o7g9g56uv f2; } gm_tdt8gkqcl7b0m;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_trqfvmjtt4sij f0; } gm_tin97tt4ud0s1;
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_tmj88sb67iu07) == 12 && _Alignof(gm_tmj88sb67iu07) == 4 && offsetof(gm_tmj88sb67iu07, f0) == 0 && offsetof(gm_tmj88sb67iu07, f1) == 8, "layout of `?Date`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; gm_th2lqbo77pvsc f3; gm_b16_8 f4; gm_b16_8 f5; gm_th2lqbo77pvsc f6; gm_b16_8 f7; gm_b16_8 f8; } gm_ts1nru0t7g7aj;
_Static_assert(sizeof(gm_t26btp89ipqmq) == 40 && _Alignof(gm_t26btp89ipqmq) == 8 && offsetof(gm_t26btp89ipqmq, f0) == 0 && offsetof(gm_t26btp89ipqmq, f1) == 8, "layout of `TomlError![]Entry`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tin97tt4ud0s1 v1; } f1; } gm_t62efos6ssciq;
_Static_assert(sizeof(gm_tdt8gkqcl7b0m) == 28 && _Alignof(gm_tdt8gkqcl7b0m) == 4 && offsetof(gm_tdt8gkqcl7b0m, f0) == 0 && offsetof(gm_tdt8gkqcl7b0m, f1) == 12 && offsetof(gm_tdt8gkqcl7b0m, f2) == 24, "layout of `Datetime`");
typedef struct { gm_ts1nru0t7g7aj f0; uint8_t f1; uint8_t pe[7]; } gm_tie69pa8pplgc;
_Static_assert(sizeof(gm_tin97tt4ud0s1) == 40 && _Alignof(gm_tin97tt4ud0s1) == 8 && offsetof(gm_tin97tt4ud0s1, f0) == 0, "layout of `SourceMap`");
_Static_assert(sizeof(gm_ts1nru0t7g7aj) == 168 && _Alignof(gm_ts1nru0t7g7aj) == 8 && offsetof(gm_ts1nru0t7g7aj, f0) == 0 && offsetof(gm_ts1nru0t7g7aj, f1) == 16 && offsetof(gm_ts1nru0t7g7aj, f2) == 32 && offsetof(gm_ts1nru0t7g7aj, f3) == 56 && offsetof(gm_ts1nru0t7g7aj, f4) == 80 && offsetof(gm_ts1nru0t7g7aj, f5) == 96 && offsetof(gm_ts1nru0t7g7aj, f6) == 112 && offsetof(gm_ts1nru0t7g7aj, f7) == 136 && offsetof(gm_ts1nru0t7g7aj, f8) == 152, "layout of `LockedPackage`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; int64_t v1; double v2; uint8_t v3; gm_tdt8gkqcl7b0m v4; gm_b16_8 v5; gm_b16_8 v6; } f1; } gm_ts70rdvc2i1hf;
typedef struct { gm_tin97tt4ud0s1 f0; uint8_t f1; uint8_t pe[7]; } gm_tv37d3dpt2opu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tv37d3dpt2opu v1; } f1; } gm_t074vrl1hb4f6;
_Static_assert(sizeof(gm_t62efos6ssciq) == 48 && _Alignof(gm_t62efos6ssciq) == 8 && offsetof(gm_t62efos6ssciq, f0) == 0 && offsetof(gm_t62efos6ssciq, f1) == 8, "layout of `string!VersionReq`");
typedef struct { gm_b16_8 f0; gm_ts70rdvc2i1hf f1; uint64_t f2; } gm_tep2d78qpo8mq;
_Static_assert(sizeof(gm_tie69pa8pplgc) == 176 && _Alignof(gm_tie69pa8pplgc) == 8 && offsetof(gm_tie69pa8pplgc, f0) == 0 && offsetof(gm_tie69pa8pplgc, f1) == 168, "layout of `?LockedPackage`");
_Static_assert(sizeof(gm_ts70rdvc2i1hf) == 40 && _Alignof(gm_ts70rdvc2i1hf) == 8 && offsetof(gm_ts70rdvc2i1hf, f0) == 0 && offsetof(gm_ts70rdvc2i1hf, f1) == 8, "layout of `Value`");
_Static_assert(sizeof(gm_tv37d3dpt2opu) == 48 && _Alignof(gm_tv37d3dpt2opu) == 8 && offsetof(gm_tv37d3dpt2opu, f0) == 0 && offsetof(gm_tv37d3dpt2opu, f1) == 40, "layout of `?Resolution`");
_Static_assert(sizeof(gm_t074vrl1hb4f6) == 56 && _Alignof(gm_t074vrl1hb4f6) == 8 && offsetof(gm_t074vrl1hb4f6, f0) == 0 && offsetof(gm_t074vrl1hb4f6, f1) == 8, "layout of `string!?Resolution`");
typedef struct { gm_tep2d78qpo8mq f0; uint8_t f1; uint8_t pe[7]; } gm_tc5kq8ijf8v7q;
_Static_assert(sizeof(gm_tep2d78qpo8mq) == 64 && _Alignof(gm_tep2d78qpo8mq) == 8 && offsetof(gm_tep2d78qpo8mq, f0) == 0 && offsetof(gm_tep2d78qpo8mq, f1) == 16 && offsetof(gm_tep2d78qpo8mq, f2) == 56, "layout of `Entry`");
_Static_assert(sizeof(gm_tc5kq8ijf8v7q) == 72 && _Alignof(gm_tc5kq8ijf8v7q) == 8 && offsetof(gm_tc5kq8ijf8v7q, f0) == 0 && offsetof(gm_tc5kq8ijf8v7q, f1) == 64, "layout of `?Entry`");
struct gm_fr_as_string_ueek2kh {
    gm_frame h;
    gm_ts70rdvc2i1hf l0; /* v */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_as_table_njgivq6 {
    gm_frame h;
    gm_ts70rdvc2i1hf l0; /* v */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_basic_string_3q58uai {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_basic_string_ml_n90kq9h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_check_package_hgpf1l9 {
    gm_frame h;
    gm_tl572d7579hns ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_describe_read_error_uikkr59 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_display_version_94faa6b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_n8lsnom {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_find_locked_83oh60j {
    gm_frame h;
    gm_ts1nru0t7g7aj l5; /* p */
    gm_tie69pa8pplgc ret;
};
struct gm_fr_fn_423lmcm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_format_04pispc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_0t23jv4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3aass3a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_484p9e9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ane7f49 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_f6rro2t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_g5opmgl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_g9g5b0g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hcca65h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hum25d9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_k399iof {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_kvsrtt1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lk5ln6l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_m2o7vq2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_nlu0p4d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_qvc703s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_r8c6rs0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_sa1940l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_is_archive_vibcvpj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_sha256_3g83n88 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_pfs7ocg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_option_less_72r3i7m {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_package_less_4m46djp {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_package_string_rn5sliu {
    gm_frame h;
    gm_tep2d78qpo8mq l2; /* e */
    gm_t3ujhu6qph7de ret;
};
struct gm_fr_parse_error_ghm43oi {
    gm_frame h;
    gm_trqfvmjtt4sij l8; /* out */
    gm_b16_8 ret;
};
struct gm_fr_parse_lock_87bbbka {
    gm_frame h;
    gm_tin97tt4ud0s1 l3; /* lock */
    gm_tc5kq8ijf8v7q l4; /* ver */
    gm_tep2d78qpo8mq l6; /* pkgs */
    gm_ts70rdvc2i1hf l10; /* it */
    gm_tep2d78qpo8mq l14; /* a */
    gm_trqfvmjtt4sij l19; /* deps */
    gm_tep2d78qpo8mq l20; /* d */
    gm_ts70rdvc2i1hf l24; /* x */
    gm_tep2d78qpo8mq l27; /* s */
    gm_tep2d78qpo8mq l29; /* s */
    gm_ts1nru0t7g7aj l32; /* package */
    gm_t62efos6ssciq ret;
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
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_read_lock_8pmv1su {
    gm_frame h;
    gm_tin97tt4ud0s1 l4; /* lock */
    gm_t074vrl1hb4f6 ret;
};
struct gm_fr_read_message_6p6ba86 {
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
struct gm_fr_regrow_cr2718s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_render_lock_bj7rst0 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* pkgs */
    gm_ts1nru0t7g7aj l4; /* p */
    gm_trqfvmjtt4sij l5; /* out */
    gm_ts1nru0t7g7aj l8; /* p */
    gm_trqfvmjtt4sij l13; /* deps */
    gm_trqfvmjtt4sij l17; /* quoted */
    gm_b16_8 ret;
};
struct gm_fr_sort_by_2q4cr01 {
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
struct gm_fr_string_metrics_otdg4n0 {
    gm_frame h;
    gm_t5ogmjn0ml54c ret;
};
struct gm_fr_toml_string_cagbrmp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_trim_fdrfe6i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_write_5bn7867 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_5cc70a8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_6s6h7ts {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_894ocpq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_90msg31 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_dp2uuhb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_g32vbf8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_g6r6ugc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_i42q2qm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_m0brg2a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_rv9cdbb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_tlurko4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_u8qima9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_vt977k2 {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq0ogca82g1f(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) void gm_f_as_string_ueek2kh(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) void gm_f_as_table_njgivq6(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_basic_string_3q58uai(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_basic_string_3q58uai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_basic_string_ml_n90kq9h(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_basic_string_ml_n90kq9h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_check_package_hgpf1l9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_check_package_hgpf1l9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_describe_read_error_uikkr59(void *env, gm_node *cx, gm_node *inst, gm_toe5fmr3vvf4d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_describe_read_error_uikkr59_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_toe5fmr3vvf4d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_display_version_94faa6b(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_display_version_94faa6b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n8lsnom(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_find_2uh93hs(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_find_locked_83oh60j(void *gm_out, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) gm_tie69pa8pplgc gm_f_find_locked_83oh60j_c(void * a0, gm_b16_8 a1, gm_th2lqbo77pvsc a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_423lmcm(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_04pispc(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_04pispc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0t23jv4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0t23jv4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3aass3a(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3aass3a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_484p9e9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_484p9e9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ane7f49(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ane7f49_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_eara94q(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_eara94q_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g5opmgl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g5opmgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g9g5b0g(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g9g5b0g_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hcca65h(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hcca65h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hum25d9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hum25d9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k399iof(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k399iof_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kvsrtt1(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kvsrtt1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lk5ln6l(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lk5ln6l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m2o7vq2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m2o7vq2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nlu0p4d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nlu0p4d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qvc703s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qvc703s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r8c6rs0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r8c6rs0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sa1940l(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sa1940l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
__attribute__((aligned(4))) void gm_f_introsort_atfr77p(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_introsort_r6p6ckl(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_archive_vibcvpj(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_sha256_3g83n88(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_is_subdir_sjdvkdc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_is_subdir_sjdvkdc_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pfs7ocg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pfs7ocg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_name_problem_6r4mp11(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_name_problem_6r4mp11_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_option_less_72r3i7m(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_option_less_72r3i7m_c(gm_th2lqbo77pvsc a0, gm_th2lqbo77pvsc a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_os_error_text_319eh6h(void *env, gm_node *cx, gm_node *inst, gm_toe5fmr3vvf4d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_os_error_text_319eh6h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_toe5fmr3vvf4d a0);
__attribute__((aligned(4))) uint8_t gm_f_package_less_4m46djp(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_package_string_rn5sliu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_package_string_rn5sliu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_parse_error_ghm43oi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_parse_error_ghm43oi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_lock_87bbbka(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_lock_87bbbka_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_toml_gjtmf79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_toml_gjtmf79_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1htqqaf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1htqqaf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_read_all_r9rh9qd(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_read_all_r9rh9qd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_read_lock_8pmv1su(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_read_lock_8pmv1su_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_read_message_6p6ba86(void *env, gm_node *cx, gm_node *inst, gm_toe5fmr3vvf4d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_read_message_6p6ba86_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_toe5fmr3vvf4d a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cr2718s(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cr2718s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_render_lock_bj7rst0(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_render_lock_bj7rst0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_sort_by_2q4cr01(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) void gm_f_sort_skeree7(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_csr3mh7spg80kh gm_f_string_metrics_otdg4n0(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_strip_prefix_b4949s8(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_toml_string_cagbrmp(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_toml_string_cagbrmp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_6sjv6rg(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_179crak(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_url_problem_38kdh3a(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_url_problem_38kdh3a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5bn7867(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5bn7867_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5cc70a8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5cc70a8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6s6h7ts(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6s6h7ts_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_894ocpq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_894ocpq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_90msg31(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_90msg31_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_buk3227(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_buk3227_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dp2uuhb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dp2uuhb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g32vbf8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g32vbf8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g6r6ugc(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g6r6ugc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_i42q2qm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_i42q2qm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_isshs6q(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_isshs6q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_m0brg2a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_m0brg2a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rv9cdbb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rv9cdbb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tlurko4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tlurko4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u8qima9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u8qima9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_vq1ifl4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_vq1ifl4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vt977k2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vt977k2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline bool gm_lt0iqiubfm7e(const uint8_t *a, const uint8_t *b);
extern const gm_cduv4b53gs5_t gm_cduv4b53gs5[1] __attribute__((aligned(8)));
extern const uint8_t gm_s0d8prec7uqsp[12];
extern const uint8_t gm_s0g8veu8021ch[3];
extern const uint8_t gm_s0tjng49g04bk[15];
extern const uint8_t gm_s1b0nuksrh572[29];
extern const uint8_t gm_s1d982oimmu24[7];
extern const uint8_t gm_s1tkkenmpa3aa[13];
extern const uint8_t gm_s22g482qk7a40[3];
extern const uint8_t gm_s2dog0ijtvmd2[32];
extern const uint8_t gm_s2j8t1jqamft8[5];
extern const uint8_t gm_s3o8vm6p6efhi[21];
extern const uint8_t gm_s3p8gug7bvl1p[3];
extern const uint8_t gm_s4bv7heri08lj[24];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s5dln0neuav6j[11];
extern const uint8_t gm_s5url3si4frr2[69];
extern const uint8_t gm_s62t7qmf3ajh5[69];
extern const uint8_t gm_s6gt8b7hsisgu[3];
extern const uint8_t gm_s827qun5pki1c[5];
extern const uint8_t gm_s8gf7bnv27fi9[7];
extern const uint8_t gm_s8rm42n03sfss[4];
extern const uint8_t gm_s9cb6j5ok7bdk[3];
extern const uint8_t gm_s9r72jgd5hb05[5];
extern const uint8_t gm_sb0ri502n42ab[16];
extern const uint8_t gm_sb54ui2amic32[2];
extern const uint8_t gm_scn17gb24fbic[16];
extern const uint8_t gm_sebidnsgqg13d[45];
extern const uint8_t gm_sf9ilivr4c86m[4];
extern const uint8_t gm_sfbr39r30psvt[4];
extern const uint8_t gm_sfvspsnv23gbt[7];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sh09ul4fvjk00[36];
extern const uint8_t gm_sh7dbt4gdrljc[19];
extern const uint8_t gm_shde4bsckk9mt[4];
extern const uint8_t gm_shoqerd2q4l99[9];
extern const uint8_t gm_sius9pki5u4e3[5];
extern const uint8_t gm_sjiaitbr3bp01[10];
extern const uint8_t gm_sjlnsaoa4hibc[8];
extern const uint8_t gm_skof48dte1s1o[13];
extern const uint8_t gm_skrj4540qohca[37];
extern const uint8_t gm_sla3alt5340mf[8];
extern const uint8_t gm_slgbfnvgul4q1[7];
extern const uint8_t gm_sllgtfi45c44a[8];
extern const uint8_t gm_sln7cduaimh0h[14];
extern const uint8_t gm_sluaq8lcmp31d[68];
extern const uint8_t gm_smee1janbl2t9[3];
extern const uint8_t gm_smr3sbhcj1goc[7];
extern const uint8_t gm_smtsfm57mr30u[24];
extern const uint8_t gm_snqvo5bgc2fch[8];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_son0j0k0t10ro[8];
extern const uint8_t gm_spchsf3taendr[3];
extern const uint8_t gm_sqh06nbksvl8i[17];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src8rnfmstvlnko[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcu4ee17t4impf[];
extern const uint8_t gm_srehvgd1sod2m[18];
extern const uint8_t gm_ssahfv3fs006c[10];
extern const uint8_t gm_sso1h04lhm0cu[32];
extern const uint8_t gm_ssou2pjir6lie[9];
extern const uint8_t gm_ssu25mmrd1p46[40];
extern const uint8_t gm_stl4dqpj6esk9[14];
extern const uint8_t gm_supi6mhbcvtna[5];
extern const uint8_t gm_svi6c6nnkemmt[13];
extern const uint8_t gm_svkl3ccbc9hel[11];
extern const gm_tmpl gm_tpl0f11vet24cfp;
extern const gm_tmpl gm_tpl2aca96qot4p8;
extern const gm_tmpl gm_tpl2dnrl9bvc2hf;
extern const gm_tmpl gm_tpl2g2o9ile1980;
extern const gm_tmpl gm_tpl34lim186g0fm;
extern const gm_tmpl gm_tpl4476c5bksft1;
extern const gm_tmpl gm_tpl4npct6bth1c7;
extern const gm_tmpl gm_tpl69qlgb4nvkqp;
extern const gm_tmpl gm_tpl6f612gert49l;
extern const gm_tmpl gm_tpl6jo4mmkdq2l1;
extern const gm_tmpl gm_tpl80egqk8smgev;
extern const gm_tmpl gm_tpl8eifhruu514e;
extern const gm_tmpl gm_tplbbsc15j8h2ga;
extern const gm_tmpl gm_tplbh7305mc9stu;
extern const gm_tmpl gm_tplc47d0vivqs48;
extern const gm_tmpl gm_tplduhq10oq213m;
extern const gm_tmpl gm_tplf2fho9tvid0p;
extern const gm_tmpl gm_tplggcatbkggmn2;
extern const gm_tmpl gm_tplgih8dfq5hun7;
extern const gm_tmpl gm_tplho1kg74nlm64;
extern const gm_tmpl gm_tpli8aunvo88ks7;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tpllcvau9l0fqcd;
extern const gm_tmpl gm_tplnmm43n0jmcod;
extern const gm_tmpl gm_tplpodff9060oeo;
extern const gm_tmpl gm_tplqf2cda88og0i;
extern const gm_tmpl gm_tplr2c5vmkfj9df;
extern const gm_tmpl gm_tplslqhr3ac3ilc;
extern const gm_tmpl gm_tplua69gir871ue;
extern const gm_tmpl gm_tpluldhqdblqoav;
extern const gm_tmpl gm_tpluvp47iqcj4uv;
extern const gm_tmpl gm_tplveaglbhvc5ls;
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
inline __attribute__((aligned(4))) void gm_f_as_string_ueek2kh(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_as_string_ueek2kh F;
    gm_b16_8 gm_l1; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 74u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_th2lqbo77pvsc gm_l2;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)0ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l1 = t7;
            gm_b16_8 t8 = gm_l1;
            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t8);
            ((uint8_t *)&gm_l2)[16] = 1;
            goto gm_lb1;
        }
gm_lb2:;
        {
            memset(&gm_l2, 0, sizeof gm_l2);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8rnfmstvlnko, 233, 45);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_as_table_njgivq6(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_as_table_njgivq6 F;
    gm_b16_8 gm_l1; /* entries */
    GM_STACK_CHECK_SHALLOW(&F, 74u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_th2lqbo77pvsc gm_l2;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)6ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l1 = t7;
            gm_b16_8 t8 = gm_l1;
            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t8);
            ((uint8_t *)&gm_l2)[16] = 1;
            goto gm_lb1;
        }
gm_lb2:;
        {
            memset(&gm_l2, 0, sizeof gm_l2);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8rnfmstvlnko, 271, 45);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_describe_read_error_uikkr59(void *env, gm_node *cx, gm_node *inst, gm_toe5fmr3vvf4d a0) {
    struct gm_fr_describe_read_error_uikkr59 F;
    gm_toe5fmr3vvf4d gm_l0; /* e */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toe5fmr3vvf4d t2 = gm_l0;
    gm_b16_8 t3 = gm_f_os_error_text_319eh6h((void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_describe_read_error_uikkr59_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_toe5fmr3vvf4d a0) {
    struct gm_fr_describe_read_error_uikkr59 F;
    gm_toe5fmr3vvf4d gm_l0; /* e */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toe5fmr3vvf4d t2 = gm_l0;
    gm_b16_8 t3 = gm_f_os_error_text_319eh6h_sso7d0d((void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_04pispc(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_04pispc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sh7dbt4gdrljc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(18));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqf2cda88og0i), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_04pispc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_04pispc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sh7dbt4gdrljc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(18));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqf2cda88og0i), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0t23jv4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_0t23jv4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sebidnsgqg13d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplduhq10oq213m), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0t23jv4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_0t23jv4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sebidnsgqg13d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplduhq10oq213m), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3aass3a(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3aass3a F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9r72jgd5hb05));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl80egqk8smgev), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3aass3a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3aass3a F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9r72jgd5hb05));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl80egqk8smgev), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_484p9e9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_484p9e9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1d982oimmu24));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplua69gir871ue), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_484p9e9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_484p9e9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1d982oimmu24));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplua69gir871ue), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ane7f49(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ane7f49 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5dln0neuav6j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl34lim186g0fm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ane7f49_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ane7f49 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5dln0neuav6j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl34lim186g0fm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f6rro2t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8gf7bnv27fi9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4476c5bksft1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f6rro2t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8gf7bnv27fi9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4476c5bksft1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g5opmgl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_g5opmgl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sluaq8lcmp31d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(67));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0f11vet24cfp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g5opmgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_g5opmgl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sluaq8lcmp31d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(67));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0f11vet24cfp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g9g5b0g(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_g9g5b0g F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svkl3ccbc9hel));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplr2c5vmkfj9df), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g9g5b0g_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_g9g5b0g F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svkl3ccbc9hel));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplr2c5vmkfj9df), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hcca65h(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hcca65h F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfbr39r30psvt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli8aunvo88ks7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hcca65h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hcca65h F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfbr39r30psvt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli8aunvo88ks7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hum25d9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hum25d9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4bv7heri08lj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(23));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl8eifhruu514e), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hum25d9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hum25d9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4bv7heri08lj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(23));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl8eifhruu514e), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k399iof(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_k399iof F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqh06nbksvl8i));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(16));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl69qlgb4nvkqp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k399iof_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_k399iof F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqh06nbksvl8i));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(16));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl69qlgb4nvkqp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kvsrtt1(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kvsrtt1 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjlnsaoa4hibc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplbh7305mc9stu), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kvsrtt1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kvsrtt1 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjlnsaoa4hibc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplbh7305mc9stu), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lk5ln6l(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0) {
    struct gm_fr_format_lk5ln6l F;
    gm_tm98ap4112hee gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tm98ap4112hee t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2dog0ijtvmd2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(31));
    gm_b16_8 t4 = gm_f_format_eara94q((void *)NULL, cx, NULL, t2, ((void *)&gm_tplc47d0vivqs48), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lk5ln6l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0) {
    struct gm_fr_format_lk5ln6l F;
    gm_tm98ap4112hee gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tm98ap4112hee t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2dog0ijtvmd2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(31));
    gm_b16_8 t4 = gm_f_format_eara94q_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplc47d0vivqs48), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m2o7vq2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_m2o7vq2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slgbfnvgul4q1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpodff9060oeo), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m2o7vq2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_m2o7vq2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slgbfnvgul4q1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpodff9060oeo), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nlu0p4d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nlu0p4d F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sh09ul4fvjk00));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(35));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpluldhqdblqoav), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nlu0p4d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nlu0p4d F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sh09ul4fvjk00));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(35));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpluldhqdblqoav), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qvc703s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qvc703s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5url3si4frr2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(68));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplho1kg74nlm64), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qvc703s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qvc703s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5url3si4frr2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(68));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplho1kg74nlm64), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r8c6rs0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_r8c6rs0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s62t7qmf3ajh5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(68));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplf2fho9tvid0p), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r8c6rs0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_r8c6rs0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s62t7qmf3ajh5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(68));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplf2fho9tvid0p), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sa1940l(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_sa1940l F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sa1940l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_sa1940l F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_archive_vibcvpj(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_archive_vibcvpj F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 21u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    void * t5 = gm_l0;
    {
        {
            uint8_t t6 = (uint8_t)(((((uint8_t *)t5) + 112))[16] != 0);
            if (t6) {
                goto gm_lb2;
            }
            gm_l1 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l1 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 73, 54);
    }
gm_lb1:;
    uint8_t t7 = gm_l1;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_read_message_6p6ba86(void *env, gm_node *cx, gm_node *inst, gm_toe5fmr3vvf4d a0) {
    struct gm_fr_read_message_6p6ba86 F;
    gm_toe5fmr3vvf4d gm_l0; /* e */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toe5fmr3vvf4d t2 = gm_l0;
    gm_b16_8 t3 = gm_f_describe_read_error_uikkr59((void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_read_message_6p6ba86_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_toe5fmr3vvf4d a0) {
    struct gm_fr_read_message_6p6ba86 F;
    gm_toe5fmr3vvf4d gm_l0; /* e */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toe5fmr3vvf4d t2 = gm_l0;
    gm_b16_8 t3 = gm_f_describe_read_error_uikkr59_sso7d0d((void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) void gm_f_sort_by_2q4cr01(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_2q4cr01 F;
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
    gm_f_introsort_atfr77p(t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_fdrfe6i F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_trim_start_179crak(t2);
    gm_b16_8 t4 = gm_f_trim_end_6sjv6rg(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5bn7867(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_5bn7867 F;
    void * gm_l0; /* l */
    gm_t9qkh0rsooc8d gm_l1; /* args */
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_shoqerd2q4l99));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_b0_1 t5 = gm_f_write_uqn5uk3((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl4npct6bth1c7), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5bn7867_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_5bn7867 F;
    void * gm_l0; /* l */
    gm_t9qkh0rsooc8d gm_l1; /* args */
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_shoqerd2q4l99));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_b0_1 t5 = gm_f_write_uqn5uk3_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl4npct6bth1c7), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5cc70a8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_5cc70a8 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_scn17gb24fbic));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(15));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplslqhr3ac3ilc), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_5cc70a8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_5cc70a8 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_scn17gb24fbic));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(15));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplslqhr3ac3ilc), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6s6h7ts(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_6s6h7ts F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s827qun5pki1c));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpllcvau9l0fqcd), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6s6h7ts_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_6s6h7ts F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s827qun5pki1c));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpllcvau9l0fqcd), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_894ocpq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_894ocpq F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ssahfv3fs006c));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplggcatbkggmn2), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_894ocpq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_894ocpq F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ssahfv3fs006c));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplggcatbkggmn2), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_90msg31(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_90msg31 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_svi6c6nnkemmt));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(12));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl6f612gert49l), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_90msg31_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_90msg31 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_svi6c6nnkemmt));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(12));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl6f612gert49l), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dp2uuhb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_dp2uuhb F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_stl4dqpj6esk9));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(13));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl2aca96qot4p8), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dp2uuhb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_dp2uuhb F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_stl4dqpj6esk9));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(13));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl2aca96qot4p8), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g32vbf8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_g32vbf8 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_smtsfm57mr30u));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(23));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpluvp47iqcj4uv), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g32vbf8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_g32vbf8 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_smtsfm57mr30u));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(23));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpluvp47iqcj4uv), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g6r6ugc(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_g6r6ugc F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0d8prec7uqsp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b0_1 t4 = gm_f_write_isshs6q((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl2g2o9ile1980), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g6r6ugc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_g6r6ugc F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0d8prec7uqsp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b0_1 t4 = gm_f_write_isshs6q_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl2g2o9ile1980), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_i42q2qm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_write_i42q2qm F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ssu25mmrd1p46));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(39));
    gm_b0_1 t5 = gm_f_write_buk3227((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplgih8dfq5hun7), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_i42q2qm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_write_i42q2qm F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ssu25mmrd1p46));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(39));
    gm_b0_1 t5 = gm_f_write_buk3227_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplgih8dfq5hun7), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_m0brg2a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_m0brg2a F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sb0ri502n42ab));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(15));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplnmm43n0jmcod), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_m0brg2a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_m0brg2a F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sb0ri502n42ab));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(15));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplnmm43n0jmcod), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rv9cdbb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_rv9cdbb F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s0tjng49g04bk));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(14));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplveaglbhvc5ls), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_rv9cdbb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_rv9cdbb F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s0tjng49g04bk));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(14));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplveaglbhvc5ls), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tlurko4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_tlurko4 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s3o8vm6p6efhi));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(20));
    gm_b0_1 t5 = gm_f_write_vq1ifl4((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplbbsc15j8h2ga), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tlurko4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_tlurko4 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s3o8vm6p6efhi));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(20));
    gm_b0_1 t5 = gm_f_write_vq1ifl4_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplbbsc15j8h2ga), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u8qima9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_u8qima9 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sln7cduaimh0h));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(13));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl2dnrl9bvc2hf), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u8qima9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_u8qima9 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sln7cduaimh0h));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(13));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl2dnrl9bvc2hf), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vt977k2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_vt977k2 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s1tkkenmpa3aa));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(12));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl6jo4mmkdq2l1), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vt977k2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_vt977k2 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s1tkkenmpa3aa));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(12));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl6jo4mmkdq2l1), t4);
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
inline bool gm_lt0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t na = GM_LD(uintptr_t, a + 8), nb = GM_LD(uintptr_t, b + 8);
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    uintptr_t m = na < nb ? na : nb;
    int c = m == 0 ? 0 : memcmp(pa, pb, m);
    return c != 0 ? c < 0 : na < nb;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_basic_string_3q58uai(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1) {
    struct gm_fr_basic_string_3q58uai F;
    gm_b16_8 gm_l0; /* s */
    uint8_t gm_l1; /* multiline */
    uint32_t gm_l3; /* max_dq */
    uint32_t gm_l4; /* doubles */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* b */
    GM_STACK_CHECK(&F, 611u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l8;
    uint8_t gm_l9;
    gm_b16_8 gm_l10;
    gm_trqfvmjtt4sij t17;
    gm_f_list_uvfu1k1((void *)&t17, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t17;
    void * t18 = (void *)((uint8_t *)&F.l2);
    uint8_t t19 = gm_l1;
    if (t19) {
        gm_b16_8 t20;
        GM_ST(void *, (uint8_t *)&t20, (void *)(gm_s8rm42n03sfss));
        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(3));
        gm_l8 = t20;
    } else {
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sb54ui2amic32));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(1));
        gm_l8 = t21;
    }
    gm_b16_8 t22 = gm_l8;
    gm_b0_1 t23 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t18, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t24 = gm_l1;
    if (t24) {
        gm_l3 = ((uint32_t)2ULL);
    } else {
        gm_l3 = ((uint32_t)0ULL);
    }
    gm_l4 = ((uint32_t)0ULL);
    gm_b16_8 t25 = gm_l0;
    gm_l5 = t25;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t26 = gm_l6;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t31 = gm_l6;
                {
                    {
                        uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t29) + (uintptr_t)t31 * 1));
                        gm_l7 = t32;
                        uint8_t t33 = gm_l7;
                        uint8_t t34 = ((t33 == ((uint8_t)34ULL)));
                        if (t34) {
                            uint32_t t35 = gm_l4;
                            uint32_t r36; bool o37 = __builtin_add_overflow(t35, ((uint32_t)1ULL), &r36);
                            if (o37) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 145, 13);
                            uint32_t t38 = r36;
                            gm_l4 = t38;
                        } else {
                            gm_l4 = ((uint32_t)0ULL);
                        }
                        {
                            {
                                uint8_t t39 = gm_l7;
                                uint8_t t40 = ((t39 == ((uint8_t)34ULL)));
                                if (!t40) {
                                    goto gm_lb7;
                                }
                                uint32_t t41 = gm_l4;
                                uint32_t t42 = gm_l3;
                                uint8_t t43 = (t41 > t42);
                                if (!t43) {
                                    goto gm_lb7;
                                }
                                void * t44 = (void *)((uint8_t *)&F.l2);
                                gm_b16_8 t45;
                                GM_ST(void *, (uint8_t *)&t45, (void *)(gm_smee1janbl2t9));
                                GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(2));
                                gm_b0_1 t46 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t44, t45);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l4 = ((uint32_t)0ULL);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                {
                                    uint8_t t47 = gm_l7;
                                    uint8_t t48 = ((t47 == ((uint8_t)8ULL)));
                                    if (!t48) {
                                        goto gm_lb9;
                                    }
                                    void * t49 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t50;
                                    GM_ST(void *, (uint8_t *)&t50, (void *)(gm_s0g8veu8021ch));
                                    GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(2));
                                    gm_b0_1 t51 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t49, t50);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb8;
                                }
gm_lb9:;
                                {
                                    uint8_t t52 = gm_l7;
                                    uint8_t t53 = ((t52 == ((uint8_t)9ULL)));
                                    if (!t53) {
                                        goto gm_lb10;
                                    }
                                    void * t54 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t55;
                                    GM_ST(void *, (uint8_t *)&t55, (void *)(gm_s22g482qk7a40));
                                    GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(2));
                                    gm_b0_1 t56 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t54, t55);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb8;
                                }
gm_lb10:;
                                {
                                    uint8_t t57 = gm_l7;
                                    uint8_t t58 = ((t57 == ((uint8_t)10ULL)));
                                    if (!t58) {
                                        goto gm_lb11;
                                    }
                                    uint8_t t59 = gm_l1;
                                    if (t59) {
                                        void * t60 = (void *)((uint8_t *)&F.l2);
                                        uint8_t t61 = gm_l7;
                                        gm_b0_1 t62 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t60, t61);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    } else {
                                        void * t63 = (void *)((uint8_t *)&F.l2);
                                        gm_b16_8 t64;
                                        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_s6gt8b7hsisgu));
                                        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(2));
                                        gm_b0_1 t65 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t63, t64);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb8;
                                }
gm_lb11:;
                                {
                                    uint8_t t66 = gm_l7;
                                    uint8_t t67 = ((t66 == ((uint8_t)12ULL)));
                                    if (!t67) {
                                        goto gm_lb12;
                                    }
                                    void * t68 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t69;
                                    GM_ST(void *, (uint8_t *)&t69, (void *)(gm_spchsf3taendr));
                                    GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(2));
                                    gm_b0_1 t70 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t68, t69);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb8;
                                }
gm_lb12:;
                                {
                                    uint8_t t71 = gm_l7;
                                    uint8_t t72 = ((t71 == ((uint8_t)13ULL)));
                                    if (!t72) {
                                        goto gm_lb13;
                                    }
                                    void * t73 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t74;
                                    GM_ST(void *, (uint8_t *)&t74, (void *)(gm_s9cb6j5ok7bdk));
                                    GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(2));
                                    gm_b0_1 t75 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t73, t74);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb8;
                                }
gm_lb13:;
                                {
                                    uint8_t t76 = gm_l7;
                                    uint8_t t77 = ((t76 == ((uint8_t)92ULL)));
                                    if (!t77) {
                                        goto gm_lb14;
                                    }
                                    void * t78 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t79;
                                    GM_ST(void *, (uint8_t *)&t79, (void *)(gm_s3p8gug7bvl1p));
                                    GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(2));
                                    gm_b0_1 t80 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t78, t79);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb8;
                                }
gm_lb14:;
                                {
                                    uint8_t t81 = gm_l7;
                                    uint8_t t82 = (t81 <= ((uint8_t)31ULL));
                                    if (t82) {
                                        gm_l9 = ((uint8_t)1);
                                    } else {
                                        uint8_t t83 = gm_l7;
                                        uint8_t t84 = ((t83 == ((uint8_t)127ULL)));
                                        gm_l9 = t84;
                                    }
                                    uint8_t t85 = gm_l9;
                                    if (t85) {
                                        void * t86 = (void *)((uint8_t *)&F.l2);
                                        uint8_t t87 = gm_l7;
                                        gm_t9qkh0rsooc8d t88;
                                        GM_ST(uint8_t, ((uint8_t *)&t88 + 0), t87);
                                        gm_b0_1 t89 = gm_f_write_5bn7867((void *)NULL, cx, NULL, t86, t88);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    } else {
                                        void * t90 = (void *)((uint8_t *)&F.l2);
                                        uint8_t t91 = gm_l7;
                                        gm_b0_1 t92 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t90, t91);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb8;
                                }
gm_lb15:;
                                gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 153, 13);
                            }
gm_lb8:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 143, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t93 = gm_l6;
            uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t94;
        }
    }
gm_lb1:;
    void * t95 = (void *)((uint8_t *)&F.l2);
    uint8_t t96 = gm_l1;
    if (t96) {
        gm_b16_8 t97;
        GM_ST(void *, (uint8_t *)&t97, (void *)(gm_s8rm42n03sfss));
        GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(3));
        gm_l10 = t97;
    } else {
        gm_b16_8 t98;
        GM_ST(void *, (uint8_t *)&t98, (void *)(gm_sb54ui2amic32));
        GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(1));
        gm_l10 = t98;
    }
    gm_b16_8 t99 = gm_l10;
    gm_b0_1 t100 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t95, t99);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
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
__attribute__((aligned(4))) gm_b16_8 gm_f_basic_string_3q58uai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1) {
    struct gm_fr_basic_string_3q58uai F;
    gm_b16_8 gm_l0; /* s */
    uint8_t gm_l1; /* multiline */
    uint32_t gm_l3; /* max_dq */
    uint32_t gm_l4; /* doubles */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* b */
    GM_STACK_CHECK(&F, 611u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l8;
    uint8_t gm_l9;
    gm_b16_8 gm_l10;
    gm_trqfvmjtt4sij t17;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t17, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t17;
    void * t18 = (void *)((uint8_t *)&F.l2);
    uint8_t t19 = gm_l1;
    if (t19) {
        gm_b16_8 t20;
        GM_ST(void *, (uint8_t *)&t20, (void *)(gm_s8rm42n03sfss));
        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(3));
        gm_l8 = t20;
    } else {
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sb54ui2amic32));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(1));
        gm_l8 = t21;
    }
    gm_b16_8 t22 = gm_l8;
    gm_b0_1 t23 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t18, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t24 = gm_l1;
    if (t24) {
        gm_l3 = ((uint32_t)2ULL);
    } else {
        gm_l3 = ((uint32_t)0ULL);
    }
    gm_l4 = ((uint32_t)0ULL);
    gm_b16_8 t25 = gm_l0;
    gm_l5 = t25;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t26 = gm_l6;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t31 = gm_l6;
                {
                    {
                        uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t29) + (uintptr_t)t31 * 1));
                        gm_l7 = t32;
                        uint8_t t33 = gm_l7;
                        uint8_t t34 = ((t33 == ((uint8_t)34ULL)));
                        if (t34) {
                            uint32_t t35 = gm_l4;
                            uint32_t r36; bool o37 = __builtin_add_overflow(t35, ((uint32_t)1ULL), &r36);
                            if (o37) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 145, 13);
                            uint32_t t38 = r36;
                            gm_l4 = t38;
                        } else {
                            gm_l4 = ((uint32_t)0ULL);
                        }
                        {
                            {
                                uint8_t t39 = gm_l7;
                                uint8_t t40 = ((t39 == ((uint8_t)34ULL)));
                                if (!t40) {
                                    goto gm_lb7;
                                }
                                uint32_t t41 = gm_l4;
                                uint32_t t42 = gm_l3;
                                uint8_t t43 = (t41 > t42);
                                if (!t43) {
                                    goto gm_lb7;
                                }
                                void * t44 = (void *)((uint8_t *)&F.l2);
                                gm_b16_8 t45;
                                GM_ST(void *, (uint8_t *)&t45, (void *)(gm_smee1janbl2t9));
                                GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(2));
                                gm_b0_1 t46 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t44, t45);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l4 = ((uint32_t)0ULL);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                {
                                    uint8_t t47 = gm_l7;
                                    uint8_t t48 = ((t47 == ((uint8_t)8ULL)));
                                    if (!t48) {
                                        goto gm_lb9;
                                    }
                                    void * t49 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t50;
                                    GM_ST(void *, (uint8_t *)&t50, (void *)(gm_s0g8veu8021ch));
                                    GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(2));
                                    gm_b0_1 t51 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t49, t50);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb8;
                                }
gm_lb9:;
                                {
                                    uint8_t t52 = gm_l7;
                                    uint8_t t53 = ((t52 == ((uint8_t)9ULL)));
                                    if (!t53) {
                                        goto gm_lb10;
                                    }
                                    void * t54 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t55;
                                    GM_ST(void *, (uint8_t *)&t55, (void *)(gm_s22g482qk7a40));
                                    GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(2));
                                    gm_b0_1 t56 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t54, t55);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb8;
                                }
gm_lb10:;
                                {
                                    uint8_t t57 = gm_l7;
                                    uint8_t t58 = ((t57 == ((uint8_t)10ULL)));
                                    if (!t58) {
                                        goto gm_lb11;
                                    }
                                    uint8_t t59 = gm_l1;
                                    if (t59) {
                                        void * t60 = (void *)((uint8_t *)&F.l2);
                                        uint8_t t61 = gm_l7;
                                        gm_b0_1 t62 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t60, t61);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    } else {
                                        void * t63 = (void *)((uint8_t *)&F.l2);
                                        gm_b16_8 t64;
                                        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_s6gt8b7hsisgu));
                                        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(2));
                                        gm_b0_1 t65 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t63, t64);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb8;
                                }
gm_lb11:;
                                {
                                    uint8_t t66 = gm_l7;
                                    uint8_t t67 = ((t66 == ((uint8_t)12ULL)));
                                    if (!t67) {
                                        goto gm_lb12;
                                    }
                                    void * t68 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t69;
                                    GM_ST(void *, (uint8_t *)&t69, (void *)(gm_spchsf3taendr));
                                    GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(2));
                                    gm_b0_1 t70 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t68, t69);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb8;
                                }
gm_lb12:;
                                {
                                    uint8_t t71 = gm_l7;
                                    uint8_t t72 = ((t71 == ((uint8_t)13ULL)));
                                    if (!t72) {
                                        goto gm_lb13;
                                    }
                                    void * t73 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t74;
                                    GM_ST(void *, (uint8_t *)&t74, (void *)(gm_s9cb6j5ok7bdk));
                                    GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(2));
                                    gm_b0_1 t75 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t73, t74);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb8;
                                }
gm_lb13:;
                                {
                                    uint8_t t76 = gm_l7;
                                    uint8_t t77 = ((t76 == ((uint8_t)92ULL)));
                                    if (!t77) {
                                        goto gm_lb14;
                                    }
                                    void * t78 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t79;
                                    GM_ST(void *, (uint8_t *)&t79, (void *)(gm_s3p8gug7bvl1p));
                                    GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(2));
                                    gm_b0_1 t80 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t78, t79);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb8;
                                }
gm_lb14:;
                                {
                                    uint8_t t81 = gm_l7;
                                    uint8_t t82 = (t81 <= ((uint8_t)31ULL));
                                    if (t82) {
                                        gm_l9 = ((uint8_t)1);
                                    } else {
                                        uint8_t t83 = gm_l7;
                                        uint8_t t84 = ((t83 == ((uint8_t)127ULL)));
                                        gm_l9 = t84;
                                    }
                                    uint8_t t85 = gm_l9;
                                    if (t85) {
                                        void * t86 = (void *)((uint8_t *)&F.l2);
                                        uint8_t t87 = gm_l7;
                                        gm_t9qkh0rsooc8d t88;
                                        GM_ST(uint8_t, ((uint8_t *)&t88 + 0), t87);
                                        gm_b0_1 t89 = gm_f_write_5bn7867_sso7d0d((void *)NULL, cx, NULL, t86, t88);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    } else {
                                        void * t90 = (void *)((uint8_t *)&F.l2);
                                        uint8_t t91 = gm_l7;
                                        gm_b0_1 t92 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t90, t91);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb8;
                                }
gm_lb15:;
                                gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 153, 13);
                            }
gm_lb8:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 143, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t93 = gm_l6;
            uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t94;
        }
    }
gm_lb1:;
    void * t95 = (void *)((uint8_t *)&F.l2);
    uint8_t t96 = gm_l1;
    if (t96) {
        gm_b16_8 t97;
        GM_ST(void *, (uint8_t *)&t97, (void *)(gm_s8rm42n03sfss));
        GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(3));
        gm_l10 = t97;
    } else {
        gm_b16_8 t98;
        GM_ST(void *, (uint8_t *)&t98, (void *)(gm_sb54ui2amic32));
        GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(1));
        gm_l10 = t98;
    }
    gm_b16_8 t99 = gm_l10;
    gm_b0_1 t100 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t95, t99);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_basic_string_ml_n90kq9h(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_basic_string_ml_n90kq9h F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* body */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5ogmjn0ml54c gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_basic_string_3q58uai((void *)NULL, cx, NULL, t2, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t3;
    gm_b16_8 t4 = gm_l0;
    gm_t5ogmjn0ml54c t5 = GM_CONV(gm_t5ogmjn0ml54c, gm_f_string_metrics_otdg4n0(t4));
    gm_l2 = t5;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 10));
    if (t6) {
        void * t7 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t9 = (uintptr_t)((uint64_t)3ULL);
        uint64_t t10 = (uintptr_t)t8;
        if (t9 > t10 || t10 > (uintptr_t)t8) gm_trap_slice(t9, t10, t8, gm_srcu4ee17t4impf, 185, 41);
        uint64_t t11 = ((uintptr_t)t8) - (uintptr_t)((uint64_t)3ULL);
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(((uint8_t *)t7 + (uintptr_t)((uint64_t)3ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(t11));
        gm_tnpifv20irnph t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
        gm_b16_8 t14 = gm_f_format_m2o7vq2((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        F.ret = t15;
        goto gm_fret;
    }
    gm_b16_8 t16 = gm_l1;
    F.ret = t16;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_basic_string_ml_n90kq9h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_basic_string_ml_n90kq9h F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* body */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5ogmjn0ml54c gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_basic_string_3q58uai_sso7d0d((void *)NULL, cx, NULL, t2, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t3;
    gm_b16_8 t4 = gm_l0;
    gm_t5ogmjn0ml54c t5 = GM_CONV(gm_t5ogmjn0ml54c, gm_f_string_metrics_otdg4n0(t4));
    gm_l2 = t5;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 10));
    if (t6) {
        void * t7 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t9 = (uintptr_t)((uint64_t)3ULL);
        uint64_t t10 = (uintptr_t)t8;
        if (t9 > t10 || t10 > (uintptr_t)t8) gm_trap_slice(t9, t10, t8, gm_srcu4ee17t4impf, 185, 41);
        uint64_t t11 = ((uintptr_t)t8) - (uintptr_t)((uint64_t)3ULL);
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(((uint8_t *)t7 + (uintptr_t)((uint64_t)3ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(t11));
        gm_tnpifv20irnph t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
        gm_b16_8 t14 = gm_f_format_m2o7vq2_sso7d0d((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        F.ret = t15;
        goto gm_fret;
    }
    gm_b16_8 t16 = gm_l1;
    F.ret = t16;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_check_package_hgpf1l9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_package_hgpf1l9 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* problem */
    gm_b16_8 gm_l2; /* url */
    gm_b16_8 gm_l3; /* problem */
    gm_b16_8 gm_l4; /* s */
    gm_b16_8 gm_l5; /* a */
    uint8_t gm_l6; /* hex */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint8_t gm_l9; /* c */
    uint8_t gm_l10; /* <tmp> */
    uint8_t gm_l11; /* <tmp> */
    GM_STACK_CHECK(&F, 1018u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l12;
    gm_th2lqbo77pvsc gm_l13;
    gm_th2lqbo77pvsc gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    {
        {
            {
                void * t15 = gm_l0;
                gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)t15));
                gm_b16_8 t17;
                GM_ST(void *, (uint8_t *)&t17, (void *)(gm_snqvo5bgc2fch));
                GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(7));
                gm_f_name_problem_6r4mp11((void *)&gm_l12, (void *)NULL, cx, NULL, t16, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
            gm_l1 = t19;
            {
                gm_b16_8 t20 = gm_l1;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t20);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t21 = gm_l0;
        gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t21) + 16));
        gm_b16_8 t23;
        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s2j8t1jqamft8));
        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(4));
        gm_f_strip_prefix_b4949s8((void *)&gm_l13, t22, t23);
    }
    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
    if (t24) {
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
        gm_l2 = t25;
    } else {
        void * t26 = gm_l0;
        gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t26) + 16));
        gm_l2 = t27;
    }
    {
        {
            {
                gm_b16_8 t28 = gm_l2;
                gm_f_url_problem_38kdh3a((void *)&gm_l14, (void *)NULL, cx, NULL, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
            if (!t29) {
                goto gm_lb4;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
            gm_l3 = t30;
            {
                void * t31 = gm_l0;
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)t31));
                gm_b16_8 t33 = gm_l3;
                gm_t6j6smj7qoctu t34;
                GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t32);
                GM_ST(gm_b16_8, ((uint8_t *)&t34 + 16), t33);
                gm_b16_8 t35 = gm_f_format_k399iof((void *)NULL, cx, NULL, &t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t36);
                goto gm_fdone;
            }
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            void * t37 = gm_l0;
            uint8_t t38 = (uint8_t)(((((uint8_t *)t37) + 32))[16] != 0);
            if (!t38) {
                goto gm_lb6;
            }
            gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)t37) + 32));
            gm_l4 = t39;
            gm_b16_8 t40 = gm_l4;
            uint8_t t41 = gm_f_is_subdir_sjdvkdc((void *)NULL, cx, NULL, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t42 = (uint8_t)!t41;
            if (t42) {
                void * t43 = gm_l0;
                gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)t43));
                gm_tnpifv20irnph t45;
                GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t44);
                gm_b16_8 t46 = gm_f_format_r8c6rs0((void *)NULL, cx, NULL, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t47);
                goto gm_fdone;
            }
            goto gm_lb5;
        }
gm_lb6:;
    }
gm_lb5:;
    {
        {
            void * t48 = gm_l0;
            uint8_t t49 = (uint8_t)(((((uint8_t *)t48) + 112))[16] != 0);
            if (!t49) {
                goto gm_lb8;
            }
            gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)t48) + 112));
            gm_l5 = t50;
            gm_b16_8 t51 = gm_l5;
            uint8_t t52 = gm_f_is_sha256_3g83n88(t51);
            uint8_t t53 = (uint8_t)!t52;
            if (t53) {
                void * t54 = gm_l0;
                gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)t54));
                gm_tnpifv20irnph t56;
                GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t55);
                gm_b16_8 t57 = gm_f_format_g5opmgl((void *)NULL, cx, NULL, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t58);
                goto gm_fdone;
            }
            goto gm_lb7;
        }
gm_lb8:;
        gm_l6 = ((uint8_t)1);
        void * t59 = gm_l0;
        gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)t59) + 96));
        gm_l7 = t60;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t61 = gm_l8;
                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t63 = (t61 < t62);
                if (!t63) {
                    goto gm_lb9;
                }
                {
                    void * t64 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t66 = gm_l8;
                    {
                        {
                            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)t64) + (uintptr_t)t66 * 1));
                            gm_l9 = t67;
                            uint8_t t68 = gm_l9;
                            gm_l10 = t68;
                            uint8_t t69 = gm_l10;
                            uint8_t t70 = (((uint8_t)48ULL) <= t69);
                            if (t70) {
                                uint8_t t71 = gm_l10;
                                uint8_t t72 = (t71 <= ((uint8_t)57ULL));
                                gm_l16 = t72;
                            } else {
                                gm_l16 = ((uint8_t)0);
                            }
                            uint8_t t73 = gm_l16;
                            if (t73) {
                                gm_l15 = ((uint8_t)1);
                            } else {
                                uint8_t t74 = gm_l9;
                                gm_l11 = t74;
                                uint8_t t75 = gm_l11;
                                uint8_t t76 = (((uint8_t)97ULL) <= t75);
                                if (t76) {
                                    uint8_t t77 = gm_l11;
                                    uint8_t t78 = (t77 <= ((uint8_t)102ULL));
                                    gm_l17 = t78;
                                } else {
                                    gm_l17 = ((uint8_t)0);
                                }
                                uint8_t t79 = gm_l17;
                                gm_l15 = t79;
                            }
                            uint8_t t80 = gm_l15;
                            uint8_t t81 = (uint8_t)!t80;
                            if (t81) {
                                gm_l6 = ((uint8_t)0);
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 60, 9);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t82 = gm_l8;
                uint64_t t83 = (uint64_t)((uint64_t)t82 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t83;
            }
        }
gm_lb9:;
        uint8_t t84 = gm_l6;
        if (t84) {
            void * t85 = gm_l0;
            uint64_t t86 = GM_LD(uint64_t, ((((uint8_t *)t85) + 96) + 8));
            uint8_t t87 = ((t86 == ((uint64_t)40ULL)));
            if (t87) {
                gm_l19 = ((uint8_t)1);
            } else {
                void * t88 = gm_l0;
                uint64_t t89 = GM_LD(uint64_t, ((((uint8_t *)t88) + 96) + 8));
                uint8_t t90 = ((t89 == ((uint64_t)64ULL)));
                gm_l19 = t90;
            }
            uint8_t t91 = gm_l19;
            gm_l18 = t91;
        } else {
            gm_l18 = ((uint8_t)0);
        }
        uint8_t t92 = gm_l18;
        uint8_t t93 = (uint8_t)!t92;
        if (t93) {
            void * t94 = gm_l0;
            gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)t94));
            gm_tnpifv20irnph t96;
            GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t95);
            gm_b16_8 t97 = gm_f_format_0t23jv4((void *)NULL, cx, NULL, t96);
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
    }
gm_lb7:;
    void * t99 = gm_l0;
    gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)t99) + 136));
    uint8_t t101 = gm_f_is_sha256_3g83n88(t100);
    uint8_t t102 = (uint8_t)!t101;
    if (t102) {
        void * t103 = gm_l0;
        gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)t103));
        gm_tnpifv20irnph t105;
        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t104);
        gm_b16_8 t106 = gm_f_format_qvc703s((void *)NULL, cx, NULL, t105);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t107);
        goto gm_fdone;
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
__attribute__((aligned(4))) void gm_f_check_package_hgpf1l9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_package_hgpf1l9 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* problem */
    gm_b16_8 gm_l2; /* url */
    gm_b16_8 gm_l3; /* problem */
    gm_b16_8 gm_l4; /* s */
    gm_b16_8 gm_l5; /* a */
    uint8_t gm_l6; /* hex */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint8_t gm_l9; /* c */
    uint8_t gm_l10; /* <tmp> */
    uint8_t gm_l11; /* <tmp> */
    GM_STACK_CHECK(&F, 1018u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l12;
    gm_th2lqbo77pvsc gm_l13;
    gm_th2lqbo77pvsc gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    {
        {
            {
                void * t15 = gm_l0;
                gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)t15));
                gm_b16_8 t17;
                GM_ST(void *, (uint8_t *)&t17, (void *)(gm_snqvo5bgc2fch));
                GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(7));
                gm_f_name_problem_6r4mp11_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t16, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
            gm_l1 = t19;
            {
                gm_b16_8 t20 = gm_l1;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t20);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t21 = gm_l0;
        gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t21) + 16));
        gm_b16_8 t23;
        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s2j8t1jqamft8));
        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(4));
        gm_f_strip_prefix_b4949s8((void *)&gm_l13, t22, t23);
    }
    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
    if (t24) {
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
        gm_l2 = t25;
    } else {
        void * t26 = gm_l0;
        gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t26) + 16));
        gm_l2 = t27;
    }
    {
        {
            {
                gm_b16_8 t28 = gm_l2;
                gm_f_url_problem_38kdh3a_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
            if (!t29) {
                goto gm_lb4;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
            gm_l3 = t30;
            {
                void * t31 = gm_l0;
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)t31));
                gm_b16_8 t33 = gm_l3;
                gm_t6j6smj7qoctu t34;
                GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t32);
                GM_ST(gm_b16_8, ((uint8_t *)&t34 + 16), t33);
                gm_b16_8 t35 = gm_f_format_k399iof_sso7d0d((void *)NULL, cx, NULL, &t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t36);
                goto gm_fdone;
            }
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            void * t37 = gm_l0;
            uint8_t t38 = (uint8_t)(((((uint8_t *)t37) + 32))[16] != 0);
            if (!t38) {
                goto gm_lb6;
            }
            gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)t37) + 32));
            gm_l4 = t39;
            gm_b16_8 t40 = gm_l4;
            uint8_t t41 = gm_f_is_subdir_sjdvkdc_sso7d0d((void *)NULL, cx, NULL, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t42 = (uint8_t)!t41;
            if (t42) {
                void * t43 = gm_l0;
                gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)t43));
                gm_tnpifv20irnph t45;
                GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t44);
                gm_b16_8 t46 = gm_f_format_r8c6rs0_sso7d0d((void *)NULL, cx, NULL, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t47);
                goto gm_fdone;
            }
            goto gm_lb5;
        }
gm_lb6:;
    }
gm_lb5:;
    {
        {
            void * t48 = gm_l0;
            uint8_t t49 = (uint8_t)(((((uint8_t *)t48) + 112))[16] != 0);
            if (!t49) {
                goto gm_lb8;
            }
            gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)t48) + 112));
            gm_l5 = t50;
            gm_b16_8 t51 = gm_l5;
            uint8_t t52 = gm_f_is_sha256_3g83n88(t51);
            uint8_t t53 = (uint8_t)!t52;
            if (t53) {
                void * t54 = gm_l0;
                gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)t54));
                gm_tnpifv20irnph t56;
                GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t55);
                gm_b16_8 t57 = gm_f_format_g5opmgl_sso7d0d((void *)NULL, cx, NULL, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t58);
                goto gm_fdone;
            }
            goto gm_lb7;
        }
gm_lb8:;
        gm_l6 = ((uint8_t)1);
        void * t59 = gm_l0;
        gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)t59) + 96));
        gm_l7 = t60;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t61 = gm_l8;
                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t63 = (t61 < t62);
                if (!t63) {
                    goto gm_lb9;
                }
                {
                    void * t64 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t66 = gm_l8;
                    {
                        {
                            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)t64) + (uintptr_t)t66 * 1));
                            gm_l9 = t67;
                            uint8_t t68 = gm_l9;
                            gm_l10 = t68;
                            uint8_t t69 = gm_l10;
                            uint8_t t70 = (((uint8_t)48ULL) <= t69);
                            if (t70) {
                                uint8_t t71 = gm_l10;
                                uint8_t t72 = (t71 <= ((uint8_t)57ULL));
                                gm_l16 = t72;
                            } else {
                                gm_l16 = ((uint8_t)0);
                            }
                            uint8_t t73 = gm_l16;
                            if (t73) {
                                gm_l15 = ((uint8_t)1);
                            } else {
                                uint8_t t74 = gm_l9;
                                gm_l11 = t74;
                                uint8_t t75 = gm_l11;
                                uint8_t t76 = (((uint8_t)97ULL) <= t75);
                                if (t76) {
                                    uint8_t t77 = gm_l11;
                                    uint8_t t78 = (t77 <= ((uint8_t)102ULL));
                                    gm_l17 = t78;
                                } else {
                                    gm_l17 = ((uint8_t)0);
                                }
                                uint8_t t79 = gm_l17;
                                gm_l15 = t79;
                            }
                            uint8_t t80 = gm_l15;
                            uint8_t t81 = (uint8_t)!t80;
                            if (t81) {
                                gm_l6 = ((uint8_t)0);
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 60, 9);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t82 = gm_l8;
                uint64_t t83 = (uint64_t)((uint64_t)t82 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t83;
            }
        }
gm_lb9:;
        uint8_t t84 = gm_l6;
        if (t84) {
            void * t85 = gm_l0;
            uint64_t t86 = GM_LD(uint64_t, ((((uint8_t *)t85) + 96) + 8));
            uint8_t t87 = ((t86 == ((uint64_t)40ULL)));
            if (t87) {
                gm_l19 = ((uint8_t)1);
            } else {
                void * t88 = gm_l0;
                uint64_t t89 = GM_LD(uint64_t, ((((uint8_t *)t88) + 96) + 8));
                uint8_t t90 = ((t89 == ((uint64_t)64ULL)));
                gm_l19 = t90;
            }
            uint8_t t91 = gm_l19;
            gm_l18 = t91;
        } else {
            gm_l18 = ((uint8_t)0);
        }
        uint8_t t92 = gm_l18;
        uint8_t t93 = (uint8_t)!t92;
        if (t93) {
            void * t94 = gm_l0;
            gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)t94));
            gm_tnpifv20irnph t96;
            GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t95);
            gm_b16_8 t97 = gm_f_format_0t23jv4_sso7d0d((void *)NULL, cx, NULL, t96);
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
    }
gm_lb7:;
    void * t99 = gm_l0;
    gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)t99) + 136));
    uint8_t t101 = gm_f_is_sha256_3g83n88(t100);
    uint8_t t102 = (uint8_t)!t101;
    if (t102) {
        void * t103 = gm_l0;
        gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)t103));
        gm_tnpifv20irnph t105;
        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t104);
        gm_b16_8 t106 = gm_f_format_qvc703s_sso7d0d((void *)NULL, cx, NULL, t105);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t107);
        goto gm_fdone;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_display_version_94faa6b(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_display_version_94faa6b F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* a */
    gm_b16_8 gm_l2; /* hash */
    gm_b16_8 gm_l3; /* v */
    GM_STACK_CHECK(&F, 629u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l4;
    uint64_t gm_l5;
    uint64_t gm_l6;
    {
        {
            void * t6 = gm_l0;
            uint8_t t7 = (uint8_t)(((((uint8_t *)t6) + 112))[16] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t6) + 112));
            gm_l1 = t8;
            gm_b16_8 t9 = gm_l1;
            gm_b16_8 t10;
            GM_ST(void *, (uint8_t *)&t10, (void *)(gm_son0j0k0t10ro));
            GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(7));
            gm_f_strip_prefix_b4949s8((void *)&gm_l4, t9, t10);
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
            if (t11) {
                gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                gm_l2 = t12;
            } else {
                gm_b16_8 t13 = gm_l1;
                gm_l2 = t13;
            }
            void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t17 = (t16 < ((uint64_t)12ULL));
            if (t17) {
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                gm_l5 = t18;
            } else {
                gm_l5 = ((uint64_t)12ULL);
            }
            uint64_t t19 = gm_l5;
            uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
            uint64_t t21 = (uintptr_t)t19;
            if (t20 > t21 || t21 > (uintptr_t)t15) gm_trap_slice(t20, t21, t15, gm_srcu4ee17t4impf, 79, 41);
            uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t14 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
            gm_tnpifv20irnph t24;
            GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t23);
            gm_b16_8 t25 = gm_f_format_ane7f49((void *)NULL, cx, NULL, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
            F.ret = t26;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t27 = gm_l0;
            uint8_t t28 = (uint8_t)(((((uint8_t *)t27) + 56))[16] != 0);
            if (!t28) {
                goto gm_lb4;
            }
            gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t27) + 56));
            gm_l3 = t29;
            gm_b16_8 t30 = gm_l3;
            gm_tnpifv20irnph t31;
            GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t30);
            gm_b16_8 t32 = gm_f_format_hcca65h((void *)NULL, cx, NULL, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
            F.ret = t33;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t34 = gm_l0;
    gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t34) + 80));
    void * t36 = gm_l0;
    void * t37 = GM_LD(void *, (((uint8_t *)t36) + 96));
    uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t36) + 96) + 8));
    void * t39 = gm_l0;
    uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t39) + 96) + 8));
    uint8_t t41 = (t40 < ((uint64_t)12ULL));
    if (t41) {
        void * t42 = gm_l0;
        uint64_t t43 = GM_LD(uint64_t, ((((uint8_t *)t42) + 96) + 8));
        gm_l6 = t43;
    } else {
        gm_l6 = ((uint64_t)12ULL);
    }
    uint64_t t44 = gm_l6;
    uint64_t t45 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t46 = (uintptr_t)t44;
    if (t45 > t46 || t46 > (uintptr_t)t38) gm_trap_slice(t45, t46, t38, gm_srcu4ee17t4impf, 82, 40);
    uint64_t t47 = ((uintptr_t)t44) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t48;
    GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t37 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
    gm_t6j6smj7qoctu t49;
    GM_ST(gm_b16_8, ((uint8_t *)&t49 + 0), t35);
    GM_ST(gm_b16_8, ((uint8_t *)&t49 + 16), t48);
    gm_b16_8 t50 = gm_f_format_kvsrtt1((void *)NULL, cx, NULL, &t49);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
    F.ret = t51;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_display_version_94faa6b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_display_version_94faa6b F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* a */
    gm_b16_8 gm_l2; /* hash */
    gm_b16_8 gm_l3; /* v */
    GM_STACK_CHECK(&F, 629u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l4;
    uint64_t gm_l5;
    uint64_t gm_l6;
    {
        {
            void * t6 = gm_l0;
            uint8_t t7 = (uint8_t)(((((uint8_t *)t6) + 112))[16] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t6) + 112));
            gm_l1 = t8;
            gm_b16_8 t9 = gm_l1;
            gm_b16_8 t10;
            GM_ST(void *, (uint8_t *)&t10, (void *)(gm_son0j0k0t10ro));
            GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(7));
            gm_f_strip_prefix_b4949s8((void *)&gm_l4, t9, t10);
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
            if (t11) {
                gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                gm_l2 = t12;
            } else {
                gm_b16_8 t13 = gm_l1;
                gm_l2 = t13;
            }
            void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t17 = (t16 < ((uint64_t)12ULL));
            if (t17) {
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                gm_l5 = t18;
            } else {
                gm_l5 = ((uint64_t)12ULL);
            }
            uint64_t t19 = gm_l5;
            uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
            uint64_t t21 = (uintptr_t)t19;
            if (t20 > t21 || t21 > (uintptr_t)t15) gm_trap_slice(t20, t21, t15, gm_srcu4ee17t4impf, 79, 41);
            uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t14 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
            gm_tnpifv20irnph t24;
            GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t23);
            gm_b16_8 t25 = gm_f_format_ane7f49_sso7d0d((void *)NULL, cx, NULL, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
            F.ret = t26;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t27 = gm_l0;
            uint8_t t28 = (uint8_t)(((((uint8_t *)t27) + 56))[16] != 0);
            if (!t28) {
                goto gm_lb4;
            }
            gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t27) + 56));
            gm_l3 = t29;
            gm_b16_8 t30 = gm_l3;
            gm_tnpifv20irnph t31;
            GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t30);
            gm_b16_8 t32 = gm_f_format_hcca65h_sso7d0d((void *)NULL, cx, NULL, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
            F.ret = t33;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    void * t34 = gm_l0;
    gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t34) + 80));
    void * t36 = gm_l0;
    void * t37 = GM_LD(void *, (((uint8_t *)t36) + 96));
    uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t36) + 96) + 8));
    void * t39 = gm_l0;
    uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t39) + 96) + 8));
    uint8_t t41 = (t40 < ((uint64_t)12ULL));
    if (t41) {
        void * t42 = gm_l0;
        uint64_t t43 = GM_LD(uint64_t, ((((uint8_t *)t42) + 96) + 8));
        gm_l6 = t43;
    } else {
        gm_l6 = ((uint64_t)12ULL);
    }
    uint64_t t44 = gm_l6;
    uint64_t t45 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t46 = (uintptr_t)t44;
    if (t45 > t46 || t46 > (uintptr_t)t38) gm_trap_slice(t45, t46, t38, gm_srcu4ee17t4impf, 82, 40);
    uint64_t t47 = ((uintptr_t)t44) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t48;
    GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t37 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
    gm_t6j6smj7qoctu t49;
    GM_ST(gm_b16_8, ((uint8_t *)&t49 + 0), t35);
    GM_ST(gm_b16_8, ((uint8_t *)&t49 + 16), t48);
    gm_b16_8 t50 = gm_f_format_kvsrtt1_sso7d0d((void *)NULL, cx, NULL, &t49);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
    F.ret = t51;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_find_locked_83oh60j(void *gm_out, void * a0, gm_b16_8 a1, const void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_locked_83oh60j F;
    void * gm_l0; /* l */
    gm_b16_8 gm_l1; /* url */
    gm_th2lqbo77pvsc gm_l2; /* subdir */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 403u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t9 = gm_l0;
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)t9));
    gm_l3 = t10;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l4;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t16 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t14) + (uintptr_t)t16 * 168), 168);
                        {
                            {
                                gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 16));
                                gm_b16_8 t18 = gm_l1;
                                uint8_t t19 = (gm_eq0iqiubfm7e(((uint8_t *)&t17), ((uint8_t *)&t18)));
                                if (!t19) {
                                    goto gm_lb7;
                                }
                                {
                                    gm_th2lqbo77pvsc t20 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l5) + 32));
                                    gm_th2lqbo77pvsc t21 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)a2));
                                    uint8_t t22 = (gm_eq0ogca82g1f(((uint8_t *)&t20), ((uint8_t *)&t21)));
                                    if (!t22) {
                                        goto gm_lb7;
                                    }
                                }
                                {
                                    gm_ts1nru0t7g7aj t23 = GM_LD(gm_ts1nru0t7g7aj, ((uint8_t *)&F.l5));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tie69pa8pplgc *)gm_out) + 169, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tie69pa8pplgc *)gm_out) + 170, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tie69pa8pplgc *)gm_out) + 172, 0);
                                    GM_ST(gm_ts1nru0t7g7aj, ((uint8_t *)&(*(gm_tie69pa8pplgc *)gm_out)), t23);
                                    ((uint8_t *)&(*(gm_tie69pa8pplgc *)gm_out))[168] = 1;
                                    goto gm_fdone;
                                }
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 91, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l4;
            uint64_t t25 = (uint64_t)((uint64_t)t24 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t25;
        }
    }
gm_lb1:;
    memset(&(*(gm_tie69pa8pplgc *)gm_out), 0, sizeof (*(gm_tie69pa8pplgc *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tie69pa8pplgc gm_f_find_locked_83oh60j_c(void * a0, gm_b16_8 a1, gm_th2lqbo77pvsc a2) { gm_tie69pa8pplgc gm_r; gm_f_find_locked_83oh60j(&gm_r, a0, a1, &a2); return gm_r; }
extern __attribute__((aligned(4))) uint8_t gm_f_is_archive_vibcvpj(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_sha256_3g83n88(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_sha256_3g83n88 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* h */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    uint8_t gm_l5; /* <tmp> */
    uint8_t gm_l6; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 234u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_b16_8 t7 = gm_l0;
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_son0j0k0t10ro));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(7));
    gm_f_strip_prefix_b4949s8((void *)&gm_l7, t7, t8);
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
        gm_l1 = t10;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t12 = (!(t11 == ((uint64_t)64ULL)));
    if (t12) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t13 = gm_l1;
    gm_l2 = t13;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l3;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t19 = gm_l3;
                {
                    {
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        gm_l4 = t20;
                        uint8_t t21 = gm_l4;
                        gm_l5 = t21;
                        uint8_t t22 = gm_l5;
                        uint8_t t23 = (((uint8_t)48ULL) <= t22);
                        if (t23) {
                            uint8_t t24 = gm_l5;
                            uint8_t t25 = (t24 <= ((uint8_t)57ULL));
                            gm_l9 = t25;
                        } else {
                            gm_l9 = ((uint8_t)0);
                        }
                        uint8_t t26 = gm_l9;
                        if (t26) {
                            gm_l8 = ((uint8_t)1);
                        } else {
                            uint8_t t27 = gm_l4;
                            gm_l6 = t27;
                            uint8_t t28 = gm_l6;
                            uint8_t t29 = (((uint8_t)97ULL) <= t28);
                            if (t29) {
                                uint8_t t30 = gm_l6;
                                uint8_t t31 = (t30 <= ((uint8_t)102ULL));
                                gm_l10 = t31;
                            } else {
                                gm_l10 = ((uint8_t)0);
                            }
                            uint8_t t32 = gm_l10;
                            gm_l8 = t32;
                        }
                        uint8_t t33 = gm_l8;
                        uint8_t t34 = (uint8_t)!t33;
                        if (t34) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 37, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t35 = gm_l3;
            uint64_t t36 = (uint64_t)((uint64_t)t35 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t36;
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
inline __attribute__((aligned(4))) uint8_t gm_f_option_less_72r3i7m(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_option_less_72r3i7m F;
    gm_th2lqbo77pvsc gm_l0; /* a */
    gm_th2lqbo77pvsc gm_l1; /* b */
    gm_b16_8 gm_l2; /* x */
    gm_b16_8 gm_l3; /* y */
    GM_STACK_CHECK_SHALLOW(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l4;
    uint8_t t5 = (uint8_t)((((uint8_t *)a0))[16] != 0);
    if (t5) {
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)a0));
        gm_l2 = t6;
    } else {
        {
            {
                uint8_t t7 = (uint8_t)((((uint8_t *)a1))[16] != 0);
                if (t7) {
                    goto gm_lb2;
                }
                gm_l4 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l4 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 202, 22);
        }
gm_lb1:;
        uint8_t t8 = gm_l4;
        F.ret = t8;
        goto gm_fret;
    }
    uint8_t t9 = (uint8_t)((((uint8_t *)a1))[16] != 0);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_l3 = t10;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l2;
    gm_b16_8 t12 = gm_l3;
    uint8_t t13 = (uint8_t)gm_lt0iqiubfm7e(((uint8_t *)&t11), ((uint8_t *)&t12));
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_option_less_72r3i7m_c(gm_th2lqbo77pvsc a0, gm_th2lqbo77pvsc a1) { return gm_f_option_less_72r3i7m(&a0, &a1); }
inline __attribute__((aligned(4))) uint8_t gm_f_package_less_4m46djp(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_package_less_4m46djp F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 231u);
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
    void * t12 = gm_l0;
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 16));
    void * t14 = gm_l1;
    gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 16));
    uint8_t t16 = (!gm_eq0iqiubfm7e(((uint8_t *)&t13), ((uint8_t *)&t15)));
    if (t16) {
        void * t17 = gm_l0;
        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 16));
        void * t19 = gm_l1;
        gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)t19) + 16));
        uint8_t t21 = (uint8_t)gm_lt0iqiubfm7e(((uint8_t *)&t18), ((uint8_t *)&t20));
        F.ret = t21;
        goto gm_fret;
    }
    {
        void * t22 = gm_l0;
        void * t23 = gm_l1;
        uint8_t t24 = gm_f_option_less_72r3i7m(&(*(gm_th2lqbo77pvsc *)(((uint8_t *)t22) + 32)), &(*(gm_th2lqbo77pvsc *)(((uint8_t *)t23) + 32)));
        F.ret = t24;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_package_string_rn5sliu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_package_string_rn5sliu F;
    gm_b16_8 gm_l0; /* t */
    gm_b16_8 gm_l1; /* key */
    GM_STACK_CHECK(&F, 370u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tc5kq8ijf8v7q gm_l3;
    gm_t3ujhu6qph7de gm_l4;
    gm_th2lqbo77pvsc gm_l5;
    {
        gm_b16_8 t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_f_find_2uh93hs((void *)&gm_l3, t2, t3);
    }
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l3))[64] != 0);
    if (t4) {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 64);
    } else {
        gm_b16_8 t5 = gm_l1;
        gm_tnpifv20irnph t6;
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t5);
        gm_b16_8 t7 = gm_f_format_nlu0p4d((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t8);
        goto gm_fdone;
    }
    {
        gm_ts70rdvc2i1hf t9 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l2) + 16));
        gm_f_as_string_ueek2kh((void *)&gm_l5, &t9);
    }
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
    if (t10) {
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        GM_ST(uint8_t, (uint8_t *)&gm_l4 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l4 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l4 + 4, 0);
        ((uint8_t *)&gm_l4)[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l4 + 8), t11);
    } else {
        gm_b16_8 t12 = gm_l1;
        gm_tnpifv20irnph t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
        gm_b16_8 t14 = gm_f_format_nlu0p4d((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        GM_ST(uint8_t, (uint8_t *)&gm_l4 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l4 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l4 + 4, 0);
        ((uint8_t *)&gm_l4)[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l4 + 8), t15);
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l4), 24);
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
inline __attribute__((aligned(4))) void gm_f_package_string_rn5sliu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_package_string_rn5sliu F;
    gm_b16_8 gm_l0; /* t */
    gm_b16_8 gm_l1; /* key */
    GM_STACK_CHECK(&F, 370u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tc5kq8ijf8v7q gm_l3;
    gm_t3ujhu6qph7de gm_l4;
    gm_th2lqbo77pvsc gm_l5;
    {
        gm_b16_8 t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_f_find_2uh93hs((void *)&gm_l3, t2, t3);
    }
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l3))[64] != 0);
    if (t4) {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 64);
    } else {
        gm_b16_8 t5 = gm_l1;
        gm_tnpifv20irnph t6;
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t5);
        gm_b16_8 t7 = gm_f_format_nlu0p4d_sso7d0d((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t8);
        goto gm_fdone;
    }
    {
        gm_ts70rdvc2i1hf t9 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l2) + 16));
        gm_f_as_string_ueek2kh((void *)&gm_l5, &t9);
    }
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
    if (t10) {
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        GM_ST(uint8_t, (uint8_t *)&gm_l4 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l4 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l4 + 4, 0);
        ((uint8_t *)&gm_l4)[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l4 + 8), t11);
    } else {
        gm_b16_8 t12 = gm_l1;
        gm_tnpifv20irnph t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
        gm_b16_8 t14 = gm_f_format_nlu0p4d_sso7d0d((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        GM_ST(uint8_t, (uint8_t *)&gm_l4 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l4 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l4 + 4, 0);
        ((uint8_t *)&gm_l4)[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l4 + 8), t15);
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l4), 24);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_parse_error_ghm43oi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_parse_error_ghm43oi F;
    gm_b16_8 gm_l0; /* text */
    gm_tbccvikg6b96e gm_l1; /* e */
    uint64_t gm_l2; /* start */
    uint64_t gm_l3; /* n */
    uint64_t gm_l4; /* nl */
    uint64_t gm_l5; /* end */
    gm_b16_8 gm_l6; /* shown */
    gm_b16_8 gm_l7; /* num */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    GM_STACK_CHECK(&F, 944u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l15;
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint64_t)1ULL);
    {
        for (;;) {
            uint64_t t23 = gm_l3;
            uint64_t t24 = GM_LD(uint64_t, ((uint8_t *)a1));
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t28 = gm_l2;
                uint64_t t29 = (uintptr_t)t28;
                uint64_t t30 = (uintptr_t)t27;
                if (t29 > t30 || t30 > (uintptr_t)t27) gm_trap_slice(t29, t30, t27, gm_srcu4ee17t4impf, 252, 24);
                uint64_t t31 = ((uintptr_t)t27) - (uintptr_t)t28;
                gm_b16_8 t32;
                GM_ST(void *, (uint8_t *)&t32, (void *)(((uint8_t *)t26 + (uintptr_t)t28 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(t31));
                gm_b16_8 t33;
                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_so514oj5nbhcu));
                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(1));
                gm_tf5srh4mp4b3i t34 = gm_f_find_nab29co(t32, t33);
                gm_l15 = t34;
                uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                if (t35) {
                    uint64_t t36 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                    gm_l4 = t36;
                } else {
                    goto gm_lb1;
                }
                uint64_t t37 = gm_l2;
                uint64_t t38 = gm_l4;
                uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
                if (o40) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 253, 18);
                uint64_t t41 = r39;
                uint64_t r42; bool o43 = __builtin_add_overflow(t37, t41, &r42);
                if (o43) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 253, 9);
                uint64_t t44 = r42;
                gm_l2 = t44;
                uint64_t t45 = gm_l3;
                uint64_t r46; bool o47 = __builtin_add_overflow(t45, ((uint64_t)1ULL), &r46);
                if (o47) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 254, 9);
                uint64_t t48 = r46;
                gm_l3 = t48;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t49 = gm_l2;
    gm_l5 = t49;
    {
        for (;;) {
            uint64_t t50 = gm_l5;
            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t52 = (t50 < t51);
            if (!t52) {
                goto gm_lb4;
            }
            void * t53 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t55 = gm_l5;
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t53) + (uintptr_t)t55 * 1));
            uint8_t t57 = (!(t56 == ((uint8_t)10ULL)));
            if (!t57) {
                goto gm_lb4;
            }
            {
                uint64_t t58 = gm_l5;
                uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                if (o60) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 257, 54);
                uint64_t t61 = r59;
                gm_l5 = t61;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t64 = gm_l2;
    uint64_t t65 = gm_l5;
    uint64_t t66 = (uintptr_t)t64;
    uint64_t t67 = (uintptr_t)t65;
    if (t66 > t67 || t67 > (uintptr_t)t63) gm_trap_slice(t66, t67, t63, gm_srcu4ee17t4impf, 258, 14);
    uint64_t t68 = ((uintptr_t)t65) - (uintptr_t)t64;
    gm_b16_8 t69;
    GM_ST(void *, (uint8_t *)&t69, (void *)(((uint8_t *)t62 + (uintptr_t)t64 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(t68));
    gm_l6 = t69;
    uint64_t t70 = GM_LD(uint64_t, ((uint8_t *)a1));
    gm_t4ce0jd3tdro4 t71;
    GM_ST(uint64_t, ((uint8_t *)&t71 + 0), t70);
    gm_b16_8 t72 = gm_f_format_sa1940l((void *)NULL, cx, NULL, t71);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t72;
    {
        gm_trqfvmjtt4sij t73;
        gm_f_list_uvfu1k1((void *)&t73, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t73;
    }
    void * t74 = (void *)((uint8_t *)&F.l8);
    uint64_t t75 = GM_LD(uint64_t, ((uint8_t *)a1));
    uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_t2lqu8jsj511d t77;
    GM_ST(uint64_t, ((uint8_t *)&t77 + 0), t75);
    GM_ST(uint64_t, ((uint8_t *)&t77 + 8), t76);
    gm_b0_1 t78 = gm_f_write_i42q2qm((void *)NULL, cx, NULL, t74, t77);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = ((uint64_t)0ULL);
    uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
    gm_l9 = t79;
    {
        for (;;) {
            uint64_t t80 = gm_l10;
            uint64_t t81 = gm_l9;
            uint8_t t82 = (t80 < t81);
            if (!t82) {
                goto gm_lb7;
            }
            {
                {
                    {
                        void * t83 = (void *)((uint8_t *)&F.l8);
                        gm_b0_1 t84 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t83, ((uint8_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 262, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t85 = gm_l10;
            uint64_t t86 = (uint64_t)((uint64_t)t85 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t86;
        }
    }
gm_lb7:;
    {
        void * t87 = (void *)((uint8_t *)&F.l8);
        gm_b16_8 t88 = gm_l7;
        gm_b16_8 t89 = gm_l6;
        gm_t6j6smj7qoctu t90;
        GM_ST(gm_b16_8, ((uint8_t *)&t90 + 0), t88);
        GM_ST(gm_b16_8, ((uint8_t *)&t90 + 16), t89);
        gm_b0_1 t91 = gm_f_write_g6r6ugc((void *)NULL, cx, NULL, t87, &t90);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
    gm_l11 = t92;
    {
        for (;;) {
            uint64_t t93 = gm_l12;
            uint64_t t94 = gm_l11;
            uint8_t t95 = (t93 < t94);
            if (!t95) {
                goto gm_lb12;
            }
            {
                {
                    {
                        void * t96 = (void *)((uint8_t *)&F.l8);
                        gm_b0_1 t97 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t96, ((uint8_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb15;
                    }
gm_lb16:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 264, 5);
                }
gm_lb15:;
            }
gm_lb14:;
            uint64_t t98 = gm_l12;
            uint64_t t99 = (uint64_t)((uint64_t)t98 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t99;
        }
    }
gm_lb12:;
    void * t100 = (void *)((uint8_t *)&F.l8);
    gm_b16_8 t101;
    GM_ST(void *, (uint8_t *)&t101, (void *)(gm_shde4bsckk9mt));
    GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(3));
    gm_b0_1 t102 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t100, t101);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = ((uint64_t)1ULL);
    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_l13 = t103;
    {
        for (;;) {
            uint64_t t104 = gm_l14;
            uint64_t t105 = gm_l13;
            uint8_t t106 = (t104 < t105);
            if (!t106) {
                goto gm_lb17;
            }
            {
                {
                    {
                        void * t107 = (void *)((uint8_t *)&F.l8);
                        gm_b0_1 t108 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t107, ((uint8_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb20;
                    }
gm_lb21:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 266, 5);
                }
gm_lb20:;
            }
gm_lb19:;
            uint64_t t109 = gm_l14;
            uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
            gm_l14 = t110;
        }
    }
gm_lb17:;
    void * t111 = (void *)((uint8_t *)&F.l8);
    gm_b16_8 t112 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 16));
    gm_tnpifv20irnph t113;
    GM_ST(gm_b16_8, ((uint8_t *)&t113 + 0), t112);
    gm_b0_1 t114 = gm_f_write_6s6h7ts((void *)NULL, cx, NULL, t111, t113);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
    gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
    F.ret = t116;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_parse_error_ghm43oi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_parse_error_ghm43oi F;
    gm_b16_8 gm_l0; /* text */
    gm_tbccvikg6b96e gm_l1; /* e */
    uint64_t gm_l2; /* start */
    uint64_t gm_l3; /* n */
    uint64_t gm_l4; /* nl */
    uint64_t gm_l5; /* end */
    gm_b16_8 gm_l6; /* shown */
    gm_b16_8 gm_l7; /* num */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    GM_STACK_CHECK(&F, 944u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l15;
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint64_t)1ULL);
    {
        for (;;) {
            uint64_t t23 = gm_l3;
            uint64_t t24 = GM_LD(uint64_t, ((uint8_t *)a1));
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t28 = gm_l2;
                uint64_t t29 = (uintptr_t)t28;
                uint64_t t30 = (uintptr_t)t27;
                if (t29 > t30 || t30 > (uintptr_t)t27) gm_trap_slice(t29, t30, t27, gm_srcu4ee17t4impf, 252, 24);
                uint64_t t31 = ((uintptr_t)t27) - (uintptr_t)t28;
                gm_b16_8 t32;
                GM_ST(void *, (uint8_t *)&t32, (void *)(((uint8_t *)t26 + (uintptr_t)t28 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(t31));
                gm_b16_8 t33;
                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_so514oj5nbhcu));
                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(1));
                gm_tf5srh4mp4b3i t34 = gm_f_find_nab29co(t32, t33);
                gm_l15 = t34;
                uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                if (t35) {
                    uint64_t t36 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                    gm_l4 = t36;
                } else {
                    goto gm_lb1;
                }
                uint64_t t37 = gm_l2;
                uint64_t t38 = gm_l4;
                uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
                if (o40) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 253, 18);
                uint64_t t41 = r39;
                uint64_t r42; bool o43 = __builtin_add_overflow(t37, t41, &r42);
                if (o43) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 253, 9);
                uint64_t t44 = r42;
                gm_l2 = t44;
                uint64_t t45 = gm_l3;
                uint64_t r46; bool o47 = __builtin_add_overflow(t45, ((uint64_t)1ULL), &r46);
                if (o47) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 254, 9);
                uint64_t t48 = r46;
                gm_l3 = t48;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t49 = gm_l2;
    gm_l5 = t49;
    {
        for (;;) {
            uint64_t t50 = gm_l5;
            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t52 = (t50 < t51);
            if (!t52) {
                goto gm_lb4;
            }
            void * t53 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t55 = gm_l5;
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t53) + (uintptr_t)t55 * 1));
            uint8_t t57 = (!(t56 == ((uint8_t)10ULL)));
            if (!t57) {
                goto gm_lb4;
            }
            {
                uint64_t t58 = gm_l5;
                uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                if (o60) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 257, 54);
                uint64_t t61 = r59;
                gm_l5 = t61;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t64 = gm_l2;
    uint64_t t65 = gm_l5;
    uint64_t t66 = (uintptr_t)t64;
    uint64_t t67 = (uintptr_t)t65;
    if (t66 > t67 || t67 > (uintptr_t)t63) gm_trap_slice(t66, t67, t63, gm_srcu4ee17t4impf, 258, 14);
    uint64_t t68 = ((uintptr_t)t65) - (uintptr_t)t64;
    gm_b16_8 t69;
    GM_ST(void *, (uint8_t *)&t69, (void *)(((uint8_t *)t62 + (uintptr_t)t64 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(t68));
    gm_l6 = t69;
    uint64_t t70 = GM_LD(uint64_t, ((uint8_t *)a1));
    gm_t4ce0jd3tdro4 t71;
    GM_ST(uint64_t, ((uint8_t *)&t71 + 0), t70);
    gm_b16_8 t72 = gm_f_format_sa1940l_sso7d0d((void *)NULL, cx, NULL, t71);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t72;
    {
        gm_trqfvmjtt4sij t73;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t73, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t73;
    }
    void * t74 = (void *)((uint8_t *)&F.l8);
    uint64_t t75 = GM_LD(uint64_t, ((uint8_t *)a1));
    uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_t2lqu8jsj511d t77;
    GM_ST(uint64_t, ((uint8_t *)&t77 + 0), t75);
    GM_ST(uint64_t, ((uint8_t *)&t77 + 8), t76);
    gm_b0_1 t78 = gm_f_write_i42q2qm_sso7d0d((void *)NULL, cx, NULL, t74, t77);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = ((uint64_t)0ULL);
    uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
    gm_l9 = t79;
    {
        for (;;) {
            uint64_t t80 = gm_l10;
            uint64_t t81 = gm_l9;
            uint8_t t82 = (t80 < t81);
            if (!t82) {
                goto gm_lb7;
            }
            {
                {
                    {
                        void * t83 = (void *)((uint8_t *)&F.l8);
                        gm_b0_1 t84 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t83, ((uint8_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 262, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t85 = gm_l10;
            uint64_t t86 = (uint64_t)((uint64_t)t85 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t86;
        }
    }
gm_lb7:;
    {
        void * t87 = (void *)((uint8_t *)&F.l8);
        gm_b16_8 t88 = gm_l7;
        gm_b16_8 t89 = gm_l6;
        gm_t6j6smj7qoctu t90;
        GM_ST(gm_b16_8, ((uint8_t *)&t90 + 0), t88);
        GM_ST(gm_b16_8, ((uint8_t *)&t90 + 16), t89);
        gm_b0_1 t91 = gm_f_write_g6r6ugc_sso7d0d((void *)NULL, cx, NULL, t87, &t90);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
    gm_l11 = t92;
    {
        for (;;) {
            uint64_t t93 = gm_l12;
            uint64_t t94 = gm_l11;
            uint8_t t95 = (t93 < t94);
            if (!t95) {
                goto gm_lb12;
            }
            {
                {
                    {
                        void * t96 = (void *)((uint8_t *)&F.l8);
                        gm_b0_1 t97 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t96, ((uint8_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb15;
                    }
gm_lb16:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 264, 5);
                }
gm_lb15:;
            }
gm_lb14:;
            uint64_t t98 = gm_l12;
            uint64_t t99 = (uint64_t)((uint64_t)t98 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t99;
        }
    }
gm_lb12:;
    void * t100 = (void *)((uint8_t *)&F.l8);
    gm_b16_8 t101;
    GM_ST(void *, (uint8_t *)&t101, (void *)(gm_shde4bsckk9mt));
    GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(3));
    gm_b0_1 t102 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t100, t101);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = ((uint64_t)1ULL);
    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_l13 = t103;
    {
        for (;;) {
            uint64_t t104 = gm_l14;
            uint64_t t105 = gm_l13;
            uint8_t t106 = (t104 < t105);
            if (!t106) {
                goto gm_lb17;
            }
            {
                {
                    {
                        void * t107 = (void *)((uint8_t *)&F.l8);
                        gm_b0_1 t108 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t107, ((uint8_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb20;
                    }
gm_lb21:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 266, 5);
                }
gm_lb20:;
            }
gm_lb19:;
            uint64_t t109 = gm_l14;
            uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
            gm_l14 = t110;
        }
    }
gm_lb17:;
    void * t111 = (void *)((uint8_t *)&F.l8);
    gm_b16_8 t112 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 16));
    gm_tnpifv20irnph t113;
    GM_ST(gm_b16_8, ((uint8_t *)&t113 + 0), t112);
    gm_b0_1 t114 = gm_f_write_6s6h7ts_sso7d0d((void *)NULL, cx, NULL, t111, t113);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
    gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
    F.ret = t116;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_parse_lock_87bbbka(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_lock_87bbbka F;
    gm_b16_8 gm_l0; /* text */
    gm_tbccvikg6b96e gm_l1; /* e */
    gm_b16_8 gm_l2; /* doc */
    int64_t gm_l5; /* v */
    gm_b16_8 gm_l7; /* items */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l11; /* t */
    gm_b16_8 gm_l12; /* source */
    gm_th2lqbo77pvsc gm_l13; /* archive */
    gm_b16_8 gm_l15; /* url */
    gm_b16_8 gm_l16; /* u */
    gm_b16_8 gm_l17; /* reference */
    gm_b16_8 gm_l18; /* rev */
    gm_b16_8 gm_l21; /* ds */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    gm_b16_8 gm_l25; /* s */
    gm_th2lqbo77pvsc gm_l26; /* subdir */
    gm_th2lqbo77pvsc gm_l28; /* version */
    gm_b16_8 gm_l30; /* name */
    gm_b16_8 gm_l31; /* checksum */
    GM_STACK_CHECK(&F, 3371u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t26btp89ipqmq gm_l33;
    uint8_t gm_l34;
    gm_t62efos6ssciq gm_l35;
    gm_tep2d78qpo8mq gm_l36;
    gm_ts70rdvc2i1hf gm_l37;
    gm_tc5kq8ijf8v7q gm_l38;
    gm_t62efos6ssciq gm_l39;
    gm_th2lqbo77pvsc gm_l40;
    gm_t3ujhu6qph7de gm_l41;
    gm_tc5kq8ijf8v7q gm_l42;
    gm_th2lqbo77pvsc gm_l43;
    uint8_t gm_l44;
    uint8_t gm_l45;
    gm_t3ujhu6qph7de gm_l46;
    gm_t3ujhu6qph7de gm_l47;
    gm_tc5kq8ijf8v7q gm_l48;
    gm_th2lqbo77pvsc gm_l49;
    gm_tc5kq8ijf8v7q gm_l50;
    gm_tc5kq8ijf8v7q gm_l51;
    gm_t3ujhu6qph7de gm_l52;
    gm_t3ujhu6qph7de gm_l53;
    gm_tl572d7579hns gm_l54;
    {
        gm_b16_8 t39 = gm_l0;
        gm_f_parse_toml_gjtmf79((void *)&gm_l33, (void *)NULL, cx, NULL, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t40 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
        if (t40) {
            gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l33) + 8));
            gm_l2 = t41;
        } else {
            {
                memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l33) + 8), 32);
            }
            {
                gm_b16_8 t42 = gm_l0;
                gm_b16_8 t43 = gm_f_parse_error_ghm43oi((void *)NULL, cx, NULL, t42, &(*(gm_tbccvikg6b96e *)((uint8_t *)&gm_l1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t43);
                goto gm_fdone;
            }
        }
        gm_trqfvmjtt4sij t44;
        gm_f_list_pfs7ocg((void *)&t44, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tin97tt4ud0s1 t45;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t45 + 0), t44);
        F.l3 = t45;
        gm_b16_8 t46 = gm_l2;
        gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
        gm_b16_8 t48;
        GM_ST(void *, (uint8_t *)&t48, (void *)(gm_sla3alt5340mf));
        GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(7));
        gm_f_find_2uh93hs((void *)&F.l4, t47, t48);
        {
            {
                uint8_t t49 = (uint8_t)((((uint8_t *)&F.l4))[64] != 0);
                if (t49) {
                    goto gm_lb2;
                }
                gm_l34 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l34 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 279, 8);
        }
gm_lb1:;
        uint8_t t50 = gm_l34;
        if (t50) {
            gm_b16_8 t51;
            GM_ST(void *, (uint8_t *)&t51, (void *)(gm_srehvgd1sod2m));
            GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(17));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t51);
            goto gm_fdone;
        }
        {
            {
                {
                    {
                        uint8_t t52 = (uint8_t)((((uint8_t *)&F.l4))[64] != 0);
                        if (!t52) gm_trap("unwrap of null", gm_srcu4ee17t4impf, 280, 19);
                        memmove(((uint8_t *)&gm_l36), ((uint8_t *)&F.l4), 64);
                        memmove(((uint8_t *)&gm_l37), (((uint8_t *)&gm_l36) + 16), 40);
                        uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l37) + 0));
                        uint8_t t54 = (uint8_t)(t53 == ((uint8_t)1ULL));
                        if (!t54) {
                            goto gm_lb5;
                        }
                        int64_t t55 = GM_LD(int64_t, (((uint8_t *)&gm_l37) + 8));
                        gm_l5 = t55;
                        int64_t t56 = gm_l5;
                        uint8_t t57 = (!(t56 == ((int64_t)1LL)));
                        if (t57) {
                            int64_t t58 = gm_l5;
                            gm_tm98ap4112hee t59;
                            GM_ST(int64_t, ((uint8_t *)&t59 + 0), t58);
                            gm_b16_8 t60 = gm_f_format_lk5ln6l((void *)NULL, cx, NULL, t59);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                            ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t61);
                            goto gm_fdone;
                        }
                        gm_b16_8 t62 = gm_l2;
                        gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                        gm_b16_8 t64;
                        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_snqvo5bgc2fch));
                        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(7));
                        gm_f_find_2uh93hs((void *)&gm_l38, t63, t64);
                        uint8_t t65 = (uint8_t)((((uint8_t *)&gm_l38))[64] != 0);
                        if (t65) {
                            memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l38), 64);
                        } else {
                            gm_tin97tt4ud0s1 t66 = GM_LD(gm_tin97tt4ud0s1, ((uint8_t *)&F.l3));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 0;
                            GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t66);
                            goto gm_fdone;
                        }
                        {
                            {
                                {
                                    {
                                        uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)&F.l6) + 16) + 0));
                                        uint8_t t68 = (uint8_t)(t67 == ((uint8_t)5ULL));
                                        if (!t68) {
                                            goto gm_lb7;
                                        }
                                        gm_b16_8 t69 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l6) + 16) + 8));
                                        gm_l7 = t69;
                                        gm_b16_8 t70 = gm_l7;
                                        gm_l8 = t70;
                                        gm_l9 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                {
                                                    uint64_t t71 = gm_l9;
                                                    uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                    uint8_t t73 = (t71 < t72);
                                                    if (!t73) {
                                                        goto gm_lb8;
                                                    }
                                                    {
                                                        {
                                                            void * t74 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                            uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                            uint64_t t76 = gm_l9;
                                                            {
                                                                {
                                                                    {
                                                                        {
                                                                            memmove(((uint8_t *)&F.l10), (((uint8_t *)t74) + (uintptr_t)t76 * 40), 40);
                                                                            gm_ts70rdvc2i1hf t77 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)&F.l10));
                                                                            gm_f_as_table_njgivq6((void *)&gm_l40, &t77);
                                                                            uint8_t t78 = (uint8_t)((((uint8_t *)&gm_l40))[16] != 0);
                                                                            if (t78) {
                                                                                gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l40));
                                                                                gm_l11 = t79;
                                                                            } else {
                                                                                gm_b16_8 t80;
                                                                                GM_ST(void *, (uint8_t *)&t80, (void *)(gm_skrj4540qohca));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(36));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t80);
                                                                                goto gm_fdone;
                                                                            }
                                                                            gm_b16_8 t81 = gm_l11;
                                                                            gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
                                                                            gm_b16_8 t83;
                                                                            GM_ST(void *, (uint8_t *)&t83, (void *)(gm_smr3sbhcj1goc));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(6));
                                                                            gm_f_package_string_rn5sliu((void *)&gm_l41, (void *)NULL, cx, NULL, t82, t83);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            uint8_t t84 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                                                                            if (t84) {
                                                                            } else {
                                                                                gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l41) + 8));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t85);
                                                                                goto gm_fdone;
                                                                            }
                                                                            gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l41) + 8));
                                                                            gm_l12 = t86;
                                                                            memset(&gm_l13, 0, sizeof gm_l13);
                                                                            {
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t87 = gm_l11;
                                                                                        gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&t87));
                                                                                        gm_b16_8 t89;
                                                                                        GM_ST(void *, (uint8_t *)&t89, (void *)(gm_sllgtfi45c44a));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(7));
                                                                                        gm_f_find_2uh93hs((void *)&gm_l42, t88, t89);
                                                                                    }
                                                                                    uint8_t t90 = (uint8_t)((((uint8_t *)&gm_l42))[64] != 0);
                                                                                    if (!t90) {
                                                                                        goto gm_lb14;
                                                                                    }
                                                                                    {
                                                                                        memmove(((uint8_t *)&F.l14), ((uint8_t *)&gm_l42), 64);
                                                                                    }
                                                                                    {
                                                                                        gm_ts70rdvc2i1hf t91 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l14) + 16));
                                                                                        gm_f_as_string_ueek2kh((void *)&gm_l13, &t91);
                                                                                    }
                                                                                    goto gm_lb13;
                                                                                }
gm_lb14:;
                                                                            }
gm_lb13:;
                                                                            gm_b16_8 t92;
                                                                            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_sr4qbrk6tlgaa));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(0));
                                                                            gm_l15 = t92;
                                                                            {
                                                                                {
                                                                                    gm_b16_8 t93 = gm_l12;
                                                                                    gm_b16_8 t94;
                                                                                    GM_ST(void *, (uint8_t *)&t94, (void *)(gm_supi6mhbcvtna));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(4));
                                                                                    gm_f_strip_prefix_b4949s8((void *)&gm_l43, t93, t94);
                                                                                    uint8_t t95 = (uint8_t)((((uint8_t *)&gm_l43))[16] != 0);
                                                                                    if (!t95) {
                                                                                        goto gm_lb16;
                                                                                    }
                                                                                    gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l43));
                                                                                    gm_l16 = t96;
                                                                                    gm_b16_8 t97 = gm_l16;
                                                                                    gm_l15 = t97;
                                                                                    goto gm_lb15;
                                                                                }
gm_lb16:;
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t98 = gm_l12;
                                                                                        gm_b16_8 t99;
                                                                                        GM_ST(void *, (uint8_t *)&t99, (void *)(gm_s2j8t1jqamft8));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(4));
                                                                                        uint8_t t100 = gm_f_starts_with_6vvt01e(t98, t99);
                                                                                        if (!t100) {
                                                                                            goto gm_lb18;
                                                                                        }
                                                                                        {
                                                                                            {
                                                                                                uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                                                                                                if (t101) {
                                                                                                    goto gm_lb20;
                                                                                                }
                                                                                                gm_l44 = ((uint8_t)0);
                                                                                                goto gm_lb19;
                                                                                            }
gm_lb20:;
                                                                                            {
                                                                                                gm_l44 = ((uint8_t)1);
                                                                                                goto gm_lb19;
                                                                                            }
gm_lb21:;
                                                                                            gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 292, 50);
                                                                                        }
gm_lb19:;
                                                                                        uint8_t t102 = gm_l44;
                                                                                        if (!t102) {
                                                                                            goto gm_lb18;
                                                                                        }
                                                                                        gm_b16_8 t103 = gm_l12;
                                                                                        gm_l15 = t103;
                                                                                        goto gm_lb17;
                                                                                    }
gm_lb18:;
                                                                                    gm_b16_8 t104 = gm_l12;
                                                                                    gm_tnpifv20irnph t105;
                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t104);
                                                                                    gm_b16_8 t106 = gm_f_format_hum25d9((void *)NULL, cx, NULL, t105);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                    ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t107);
                                                                                    goto gm_fdone;
                                                                                }
gm_lb17:;
                                                                            }
gm_lb15:;
                                                                        }
                                                                        {
                                                                            gm_b16_8 t108;
                                                                            GM_ST(void *, (uint8_t *)&t108, (void *)(gm_sr4qbrk6tlgaa));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t108 + 8, (uintptr_t)(0));
                                                                            gm_l17 = t108;
                                                                            gm_b16_8 t109;
                                                                            GM_ST(void *, (uint8_t *)&t109, (void *)(gm_sr4qbrk6tlgaa));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(0));
                                                                            gm_l18 = t109;
                                                                            {
                                                                                {
                                                                                    uint8_t t110 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                                                                                    if (t110) {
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
                                                                                gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 299, 12);
                                                                            }
gm_lb22:;
                                                                            uint8_t t111 = gm_l45;
                                                                            if (t111) {
                                                                                {
                                                                                    gm_b16_8 t112 = gm_l11;
                                                                                    gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
                                                                                    gm_b16_8 t114;
                                                                                    GM_ST(void *, (uint8_t *)&t114, (void *)(gm_sjiaitbr3bp01));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(9));
                                                                                    gm_f_package_string_rn5sliu((void *)&gm_l46, (void *)NULL, cx, NULL, t113, t114);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                }
                                                                                uint8_t t115 = (uint8_t)!((((uint8_t *)&gm_l46))[0] != 0);
                                                                                if (t115) {
                                                                                } else {
                                                                                    gm_b16_8 t116 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l46) + 8));
                                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                    ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t116);
                                                                                    goto gm_fdone;
                                                                                }
                                                                                gm_b16_8 t117 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l46) + 8));
                                                                                gm_l17 = t117;
                                                                                {
                                                                                    gm_b16_8 t118 = gm_l11;
                                                                                    gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&t118));
                                                                                    gm_b16_8 t120;
                                                                                    GM_ST(void *, (uint8_t *)&t120, (void *)(gm_sf9ilivr4c86m));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(3));
                                                                                    gm_f_package_string_rn5sliu((void *)&gm_l47, (void *)NULL, cx, NULL, t119, t120);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                }
                                                                                uint8_t t121 = (uint8_t)!((((uint8_t *)&gm_l47))[0] != 0);
                                                                                if (t121) {
                                                                                } else {
                                                                                    gm_b16_8 t122 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l47) + 8));
                                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                    ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t122);
                                                                                    goto gm_fdone;
                                                                                }
                                                                                gm_b16_8 t123 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l47) + 8));
                                                                                gm_l18 = t123;
                                                                            }
                                                                            gm_trqfvmjtt4sij t124;
                                                                            gm_f_list_epvducg((void *)&t124, (void *)NULL, cx, NULL);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            F.l19 = t124;
                                                                            {
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t125 = gm_l11;
                                                                                        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
                                                                                        gm_b16_8 t127;
                                                                                        GM_ST(void *, (uint8_t *)&t127, (void *)(gm_skof48dte1s1o));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(12));
                                                                                        gm_f_find_2uh93hs((void *)&gm_l48, t126, t127);
                                                                                    }
                                                                                    uint8_t t128 = (uint8_t)((((uint8_t *)&gm_l48))[64] != 0);
                                                                                    if (!t128) {
                                                                                        goto gm_lb26;
                                                                                    }
                                                                                    {
                                                                                        memmove(((uint8_t *)&F.l20), ((uint8_t *)&gm_l48), 64);
                                                                                    }
                                                                                    {
                                                                                        {
                                                                                            uint8_t t129 = GM_LD(uint8_t, ((((uint8_t *)&F.l20) + 16) + 0));
                                                                                            uint8_t t130 = (uint8_t)(t129 == ((uint8_t)5ULL));
                                                                                            if (!t130) {
                                                                                                goto gm_lb28;
                                                                                            }
                                                                                            gm_b16_8 t131 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l20) + 16) + 8));
                                                                                            gm_l21 = t131;
                                                                                            gm_b16_8 t132 = gm_l21;
                                                                                            gm_l22 = t132;
                                                                                            gm_l23 = ((uint64_t)0ULL);
                                                                                            {
                                                                                                for (;;) {
                                                                                                    uint64_t t133 = gm_l23;
                                                                                                    uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                                                    uint8_t t135 = (t133 < t134);
                                                                                                    if (!t135) {
                                                                                                        goto gm_lb29;
                                                                                                    }
                                                                                                    {
                                                                                                        void * t136 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                                                                        uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                                                        uint64_t t138 = gm_l23;
                                                                                                        {
                                                                                                            {
                                                                                                                {
                                                                                                                    memmove(((uint8_t *)&F.l24), (((uint8_t *)t136) + (uintptr_t)t138 * 40), 40);
                                                                                                                }
                                                                                                                {
                                                                                                                    gm_ts70rdvc2i1hf t139 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)&F.l24));
                                                                                                                    gm_f_as_string_ueek2kh((void *)&gm_l49, &t139);
                                                                                                                }
                                                                                                                uint8_t t140 = (uint8_t)((((uint8_t *)&gm_l49))[16] != 0);
                                                                                                                if (t140) {
                                                                                                                    gm_b16_8 t141 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l49));
                                                                                                                    gm_l25 = t141;
                                                                                                                } else {
                                                                                                                    gm_b16_8 t142;
                                                                                                                    GM_ST(void *, (uint8_t *)&t142, (void *)(gm_s1b0nuksrh572));
                                                                                                                    GM_ST(uintptr_t, (uint8_t *)&t142 + 8, (uintptr_t)(28));
                                                                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                                                    ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t142);
                                                                                                                    goto gm_fdone;
                                                                                                                }
                                                                                                                void * t143 = (void *)((uint8_t *)&F.l19);
                                                                                                                gm_b16_8 t144 = gm_l25;
                                                                                                                gm_b0_1 t145 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t143, t144);
                                                                                                                if (gm_unw.kind) {
                                                                                                                    goto gm_lad;
                                                                                                                }
                                                                                                                goto gm_lb32;
                                                                                                            }
gm_lb33:;
                                                                                                            gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 306, 13);
                                                                                                        }
gm_lb32:;
                                                                                                    }
gm_lb31:;
                                                                                                    uint64_t t146 = gm_l23;
                                                                                                    uint64_t t147 = (uint64_t)((uint64_t)t146 + (uint64_t)((uint64_t)1ULL));
                                                                                                    gm_l23 = t147;
                                                                                                }
                                                                                            }
gm_lb29:;
                                                                                            goto gm_lb27;
                                                                                        }
gm_lb28:;
                                                                                        gm_b16_8 t148;
                                                                                        GM_ST(void *, (uint8_t *)&t148, (void *)(gm_sso1h04lhm0cu));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t148 + 8, (uintptr_t)(31));
                                                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                        ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t148);
                                                                                        goto gm_fdone;
                                                                                    }
gm_lb27:;
                                                                                    goto gm_lb25;
                                                                                }
gm_lb26:;
                                                                            }
gm_lb25:;
                                                                        }
                                                                        {
                                                                            memset(&gm_l26, 0, sizeof gm_l26);
                                                                            {
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t149 = gm_l11;
                                                                                        gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&t149));
                                                                                        gm_b16_8 t151;
                                                                                        GM_ST(void *, (uint8_t *)&t151, (void *)(gm_sfvspsnv23gbt));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t151 + 8, (uintptr_t)(6));
                                                                                        gm_f_find_2uh93hs((void *)&gm_l50, t150, t151);
                                                                                    }
                                                                                    uint8_t t152 = (uint8_t)((((uint8_t *)&gm_l50))[64] != 0);
                                                                                    if (!t152) {
                                                                                        goto gm_lb35;
                                                                                    }
                                                                                    {
                                                                                        memmove(((uint8_t *)&F.l27), ((uint8_t *)&gm_l50), 64);
                                                                                    }
                                                                                    {
                                                                                        gm_ts70rdvc2i1hf t153 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l27) + 16));
                                                                                        gm_f_as_string_ueek2kh((void *)&gm_l26, &t153);
                                                                                    }
                                                                                    goto gm_lb34;
                                                                                }
gm_lb35:;
                                                                            }
gm_lb34:;
                                                                            memset(&gm_l28, 0, sizeof gm_l28);
                                                                            {
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t154 = gm_l11;
                                                                                        gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&t154));
                                                                                        gm_b16_8 t156;
                                                                                        GM_ST(void *, (uint8_t *)&t156, (void *)(gm_sla3alt5340mf));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(7));
                                                                                        gm_f_find_2uh93hs((void *)&gm_l51, t155, t156);
                                                                                    }
                                                                                    uint8_t t157 = (uint8_t)((((uint8_t *)&gm_l51))[64] != 0);
                                                                                    if (!t157) {
                                                                                        goto gm_lb37;
                                                                                    }
                                                                                    {
                                                                                        memmove(((uint8_t *)&F.l29), ((uint8_t *)&gm_l51), 64);
                                                                                    }
                                                                                    {
                                                                                        gm_ts70rdvc2i1hf t158 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l29) + 16));
                                                                                        gm_f_as_string_ueek2kh((void *)&gm_l28, &t158);
                                                                                    }
                                                                                    goto gm_lb36;
                                                                                }
gm_lb37:;
                                                                            }
gm_lb36:;
                                                                            gm_b16_8 t159 = gm_l11;
                                                                            gm_b16_8 t160 = GM_LD(gm_b16_8, ((uint8_t *)&t159));
                                                                            gm_b16_8 t161;
                                                                            GM_ST(void *, (uint8_t *)&t161, (void *)(gm_sius9pki5u4e3));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t161 + 8, (uintptr_t)(4));
                                                                            gm_f_package_string_rn5sliu((void *)&gm_l52, (void *)NULL, cx, NULL, t160, t161);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            uint8_t t162 = (uint8_t)!((((uint8_t *)&gm_l52))[0] != 0);
                                                                            if (t162) {
                                                                            } else {
                                                                                gm_b16_8 t163 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 8));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t163);
                                                                                goto gm_fdone;
                                                                            }
                                                                            gm_b16_8 t164 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 8));
                                                                            gm_l30 = t164;
                                                                            gm_b16_8 t165 = gm_l11;
                                                                            gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)&t165));
                                                                            gm_b16_8 t167;
                                                                            GM_ST(void *, (uint8_t *)&t167, (void *)(gm_ssou2pjir6lie));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t167 + 8, (uintptr_t)(8));
                                                                            gm_f_package_string_rn5sliu((void *)&gm_l53, (void *)NULL, cx, NULL, t166, t167);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            uint8_t t168 = (uint8_t)!((((uint8_t *)&gm_l53))[0] != 0);
                                                                            if (t168) {
                                                                            } else {
                                                                                gm_b16_8 t169 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t169);
                                                                                goto gm_fdone;
                                                                            }
                                                                            gm_b16_8 t170 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                                                                            gm_l31 = t170;
                                                                            gm_b16_8 t171 = gm_l30;
                                                                            gm_b16_8 t172 = gm_l15;
                                                                            gm_b16_8 t173 = gm_l17;
                                                                            gm_b16_8 t174 = gm_l18;
                                                                            gm_b16_8 t175 = gm_l31;
                                                                            gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                                                                            gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
                                                                            gm_th2lqbo77pvsc t178 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l26));
                                                                            gm_th2lqbo77pvsc t179 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l28));
                                                                            gm_th2lqbo77pvsc t180 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l13));
                                                                            gm_ts1nru0t7g7aj t181;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 0), t171);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 16), t172);
                                                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t181 + 32), t178);
                                                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t181 + 56), t179);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 80), t173);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 96), t174);
                                                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t181 + 112), t180);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 136), t175);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 152), t177);
                                                                            F.l32 = t181;
                                                                        }
                                                                        {
                                                                            void * t182 = (void *)((uint8_t *)&F.l32);
                                                                            gm_f_check_package_hgpf1l9((void *)&gm_l54, (void *)NULL, cx, NULL, t182);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            uint8_t t183 = (uint8_t)!((((uint8_t *)&gm_l54))[0] != 0);
                                                                            if (t183) {
                                                                            } else {
                                                                                gm_b16_8 t184 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l54) + 8));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t184);
                                                                                goto gm_fdone;
                                                                            }
                                                                            void * t185 = (void *)((uint8_t *)&F.l3);
                                                                            gm_b0_1 t186 = gm_f_push_1htqqaf((void *)NULL, cx, NULL, t185, &(*(gm_ts1nru0t7g7aj *)((uint8_t *)&F.l32)));
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            goto gm_lb11;
                                                                        }
                                                                    }
gm_lb12:;
                                                                }
                                                                {
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 284, 5);
                                                                }
                                                            }
gm_lb11:;
                                                        }
                                                    }
gm_lb10:;
                                                }
                                                {
                                                    uint64_t t187 = gm_l9;
                                                    uint64_t t188 = (uint64_t)((uint64_t)t187 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l9 = t188;
                                                }
                                            }
                                        }
gm_lb8:;
                                    }
                                    {
                                        gm_tin97tt4ud0s1 t189 = GM_LD(gm_tin97tt4ud0s1, ((uint8_t *)&F.l3));
                                        GM_ST(uint8_t, (uint8_t *)&gm_l39 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&gm_l39 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&gm_l39 + 4, 0);
                                        ((uint8_t *)&gm_l39)[0] = 0;
                                        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&gm_l39 + 8), t189);
                                        goto gm_lb6;
                                    }
                                }
gm_lb7:;
                            }
                            {
                                gm_b16_8 t190;
                                GM_ST(void *, (uint8_t *)&t190, (void *)(gm_skrj4540qohca));
                                GM_ST(uintptr_t, (uint8_t *)&t190 + 8, (uintptr_t)(36));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t190);
                                goto gm_fdone;
                                gm_l39 = GM_ZERO(gm_t62efos6ssciq);
                            }
                        }
gm_lb6:;
                    }
                    {
                        memmove(((uint8_t *)&gm_l35), ((uint8_t *)&gm_l39), 48);
                        goto gm_lb4;
                    }
                }
gm_lb5:;
            }
            {
                gm_b16_8 t191;
                GM_ST(void *, (uint8_t *)&t191, (void *)(gm_srehvgd1sod2m));
                GM_ST(uintptr_t, (uint8_t *)&t191 + 8, (uintptr_t)(17));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t191);
                goto gm_fdone;
                gm_l35 = GM_ZERO(gm_t62efos6ssciq);
            }
        }
gm_lb4:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l35), 48);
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
__attribute__((aligned(4))) void gm_f_parse_lock_87bbbka_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_lock_87bbbka F;
    gm_b16_8 gm_l0; /* text */
    gm_tbccvikg6b96e gm_l1; /* e */
    gm_b16_8 gm_l2; /* doc */
    int64_t gm_l5; /* v */
    gm_b16_8 gm_l7; /* items */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l11; /* t */
    gm_b16_8 gm_l12; /* source */
    gm_th2lqbo77pvsc gm_l13; /* archive */
    gm_b16_8 gm_l15; /* url */
    gm_b16_8 gm_l16; /* u */
    gm_b16_8 gm_l17; /* reference */
    gm_b16_8 gm_l18; /* rev */
    gm_b16_8 gm_l21; /* ds */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    gm_b16_8 gm_l25; /* s */
    gm_th2lqbo77pvsc gm_l26; /* subdir */
    gm_th2lqbo77pvsc gm_l28; /* version */
    gm_b16_8 gm_l30; /* name */
    gm_b16_8 gm_l31; /* checksum */
    GM_STACK_CHECK(&F, 3371u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t26btp89ipqmq gm_l33;
    uint8_t gm_l34;
    gm_t62efos6ssciq gm_l35;
    gm_tep2d78qpo8mq gm_l36;
    gm_ts70rdvc2i1hf gm_l37;
    gm_tc5kq8ijf8v7q gm_l38;
    gm_t62efos6ssciq gm_l39;
    gm_th2lqbo77pvsc gm_l40;
    gm_t3ujhu6qph7de gm_l41;
    gm_tc5kq8ijf8v7q gm_l42;
    gm_th2lqbo77pvsc gm_l43;
    uint8_t gm_l44;
    uint8_t gm_l45;
    gm_t3ujhu6qph7de gm_l46;
    gm_t3ujhu6qph7de gm_l47;
    gm_tc5kq8ijf8v7q gm_l48;
    gm_th2lqbo77pvsc gm_l49;
    gm_tc5kq8ijf8v7q gm_l50;
    gm_tc5kq8ijf8v7q gm_l51;
    gm_t3ujhu6qph7de gm_l52;
    gm_t3ujhu6qph7de gm_l53;
    gm_tl572d7579hns gm_l54;
    {
        gm_b16_8 t39 = gm_l0;
        gm_f_parse_toml_gjtmf79_sso7d0d((void *)&gm_l33, (void *)NULL, cx, NULL, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t40 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
        if (t40) {
            gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l33) + 8));
            gm_l2 = t41;
        } else {
            {
                memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l33) + 8), 32);
            }
            {
                gm_b16_8 t42 = gm_l0;
                gm_b16_8 t43 = gm_f_parse_error_ghm43oi_sso7d0d((void *)NULL, cx, NULL, t42, &(*(gm_tbccvikg6b96e *)((uint8_t *)&gm_l1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t43);
                goto gm_fdone;
            }
        }
        gm_trqfvmjtt4sij t44;
        gm_f_list_pfs7ocg_sso7d0d((void *)&t44, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tin97tt4ud0s1 t45;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t45 + 0), t44);
        F.l3 = t45;
        gm_b16_8 t46 = gm_l2;
        gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
        gm_b16_8 t48;
        GM_ST(void *, (uint8_t *)&t48, (void *)(gm_sla3alt5340mf));
        GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(7));
        gm_f_find_2uh93hs((void *)&F.l4, t47, t48);
        {
            {
                uint8_t t49 = (uint8_t)((((uint8_t *)&F.l4))[64] != 0);
                if (t49) {
                    goto gm_lb2;
                }
                gm_l34 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l34 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 279, 8);
        }
gm_lb1:;
        uint8_t t50 = gm_l34;
        if (t50) {
            gm_b16_8 t51;
            GM_ST(void *, (uint8_t *)&t51, (void *)(gm_srehvgd1sod2m));
            GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(17));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t51);
            goto gm_fdone;
        }
        {
            {
                {
                    {
                        uint8_t t52 = (uint8_t)((((uint8_t *)&F.l4))[64] != 0);
                        if (!t52) gm_trap("unwrap of null", gm_srcu4ee17t4impf, 280, 19);
                        memmove(((uint8_t *)&gm_l36), ((uint8_t *)&F.l4), 64);
                        memmove(((uint8_t *)&gm_l37), (((uint8_t *)&gm_l36) + 16), 40);
                        uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l37) + 0));
                        uint8_t t54 = (uint8_t)(t53 == ((uint8_t)1ULL));
                        if (!t54) {
                            goto gm_lb5;
                        }
                        int64_t t55 = GM_LD(int64_t, (((uint8_t *)&gm_l37) + 8));
                        gm_l5 = t55;
                        int64_t t56 = gm_l5;
                        uint8_t t57 = (!(t56 == ((int64_t)1LL)));
                        if (t57) {
                            int64_t t58 = gm_l5;
                            gm_tm98ap4112hee t59;
                            GM_ST(int64_t, ((uint8_t *)&t59 + 0), t58);
                            gm_b16_8 t60 = gm_f_format_lk5ln6l_sso7d0d((void *)NULL, cx, NULL, t59);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                            ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t61);
                            goto gm_fdone;
                        }
                        gm_b16_8 t62 = gm_l2;
                        gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                        gm_b16_8 t64;
                        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_snqvo5bgc2fch));
                        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(7));
                        gm_f_find_2uh93hs((void *)&gm_l38, t63, t64);
                        uint8_t t65 = (uint8_t)((((uint8_t *)&gm_l38))[64] != 0);
                        if (t65) {
                            memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l38), 64);
                        } else {
                            gm_tin97tt4ud0s1 t66 = GM_LD(gm_tin97tt4ud0s1, ((uint8_t *)&F.l3));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 0;
                            GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t66);
                            goto gm_fdone;
                        }
                        {
                            {
                                {
                                    {
                                        uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)&F.l6) + 16) + 0));
                                        uint8_t t68 = (uint8_t)(t67 == ((uint8_t)5ULL));
                                        if (!t68) {
                                            goto gm_lb7;
                                        }
                                        gm_b16_8 t69 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l6) + 16) + 8));
                                        gm_l7 = t69;
                                        gm_b16_8 t70 = gm_l7;
                                        gm_l8 = t70;
                                        gm_l9 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                {
                                                    uint64_t t71 = gm_l9;
                                                    uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                    uint8_t t73 = (t71 < t72);
                                                    if (!t73) {
                                                        goto gm_lb8;
                                                    }
                                                    {
                                                        {
                                                            void * t74 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                            uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                            uint64_t t76 = gm_l9;
                                                            {
                                                                {
                                                                    {
                                                                        {
                                                                            memmove(((uint8_t *)&F.l10), (((uint8_t *)t74) + (uintptr_t)t76 * 40), 40);
                                                                            gm_ts70rdvc2i1hf t77 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)&F.l10));
                                                                            gm_f_as_table_njgivq6((void *)&gm_l40, &t77);
                                                                            uint8_t t78 = (uint8_t)((((uint8_t *)&gm_l40))[16] != 0);
                                                                            if (t78) {
                                                                                gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l40));
                                                                                gm_l11 = t79;
                                                                            } else {
                                                                                gm_b16_8 t80;
                                                                                GM_ST(void *, (uint8_t *)&t80, (void *)(gm_skrj4540qohca));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(36));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t80);
                                                                                goto gm_fdone;
                                                                            }
                                                                            gm_b16_8 t81 = gm_l11;
                                                                            gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
                                                                            gm_b16_8 t83;
                                                                            GM_ST(void *, (uint8_t *)&t83, (void *)(gm_smr3sbhcj1goc));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(6));
                                                                            gm_f_package_string_rn5sliu_sso7d0d((void *)&gm_l41, (void *)NULL, cx, NULL, t82, t83);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            uint8_t t84 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                                                                            if (t84) {
                                                                            } else {
                                                                                gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l41) + 8));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t85);
                                                                                goto gm_fdone;
                                                                            }
                                                                            gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l41) + 8));
                                                                            gm_l12 = t86;
                                                                            memset(&gm_l13, 0, sizeof gm_l13);
                                                                            {
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t87 = gm_l11;
                                                                                        gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&t87));
                                                                                        gm_b16_8 t89;
                                                                                        GM_ST(void *, (uint8_t *)&t89, (void *)(gm_sllgtfi45c44a));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(7));
                                                                                        gm_f_find_2uh93hs((void *)&gm_l42, t88, t89);
                                                                                    }
                                                                                    uint8_t t90 = (uint8_t)((((uint8_t *)&gm_l42))[64] != 0);
                                                                                    if (!t90) {
                                                                                        goto gm_lb14;
                                                                                    }
                                                                                    {
                                                                                        memmove(((uint8_t *)&F.l14), ((uint8_t *)&gm_l42), 64);
                                                                                    }
                                                                                    {
                                                                                        gm_ts70rdvc2i1hf t91 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l14) + 16));
                                                                                        gm_f_as_string_ueek2kh((void *)&gm_l13, &t91);
                                                                                    }
                                                                                    goto gm_lb13;
                                                                                }
gm_lb14:;
                                                                            }
gm_lb13:;
                                                                            gm_b16_8 t92;
                                                                            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_sr4qbrk6tlgaa));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(0));
                                                                            gm_l15 = t92;
                                                                            {
                                                                                {
                                                                                    gm_b16_8 t93 = gm_l12;
                                                                                    gm_b16_8 t94;
                                                                                    GM_ST(void *, (uint8_t *)&t94, (void *)(gm_supi6mhbcvtna));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(4));
                                                                                    gm_f_strip_prefix_b4949s8((void *)&gm_l43, t93, t94);
                                                                                    uint8_t t95 = (uint8_t)((((uint8_t *)&gm_l43))[16] != 0);
                                                                                    if (!t95) {
                                                                                        goto gm_lb16;
                                                                                    }
                                                                                    gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l43));
                                                                                    gm_l16 = t96;
                                                                                    gm_b16_8 t97 = gm_l16;
                                                                                    gm_l15 = t97;
                                                                                    goto gm_lb15;
                                                                                }
gm_lb16:;
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t98 = gm_l12;
                                                                                        gm_b16_8 t99;
                                                                                        GM_ST(void *, (uint8_t *)&t99, (void *)(gm_s2j8t1jqamft8));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(4));
                                                                                        uint8_t t100 = gm_f_starts_with_6vvt01e(t98, t99);
                                                                                        if (!t100) {
                                                                                            goto gm_lb18;
                                                                                        }
                                                                                        {
                                                                                            {
                                                                                                uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                                                                                                if (t101) {
                                                                                                    goto gm_lb20;
                                                                                                }
                                                                                                gm_l44 = ((uint8_t)0);
                                                                                                goto gm_lb19;
                                                                                            }
gm_lb20:;
                                                                                            {
                                                                                                gm_l44 = ((uint8_t)1);
                                                                                                goto gm_lb19;
                                                                                            }
gm_lb21:;
                                                                                            gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 292, 50);
                                                                                        }
gm_lb19:;
                                                                                        uint8_t t102 = gm_l44;
                                                                                        if (!t102) {
                                                                                            goto gm_lb18;
                                                                                        }
                                                                                        gm_b16_8 t103 = gm_l12;
                                                                                        gm_l15 = t103;
                                                                                        goto gm_lb17;
                                                                                    }
gm_lb18:;
                                                                                    gm_b16_8 t104 = gm_l12;
                                                                                    gm_tnpifv20irnph t105;
                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t104);
                                                                                    gm_b16_8 t106 = gm_f_format_hum25d9_sso7d0d((void *)NULL, cx, NULL, t105);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                    ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t107);
                                                                                    goto gm_fdone;
                                                                                }
gm_lb17:;
                                                                            }
gm_lb15:;
                                                                        }
                                                                        {
                                                                            gm_b16_8 t108;
                                                                            GM_ST(void *, (uint8_t *)&t108, (void *)(gm_sr4qbrk6tlgaa));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t108 + 8, (uintptr_t)(0));
                                                                            gm_l17 = t108;
                                                                            gm_b16_8 t109;
                                                                            GM_ST(void *, (uint8_t *)&t109, (void *)(gm_sr4qbrk6tlgaa));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(0));
                                                                            gm_l18 = t109;
                                                                            {
                                                                                {
                                                                                    uint8_t t110 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                                                                                    if (t110) {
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
                                                                                gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 299, 12);
                                                                            }
gm_lb22:;
                                                                            uint8_t t111 = gm_l45;
                                                                            if (t111) {
                                                                                {
                                                                                    gm_b16_8 t112 = gm_l11;
                                                                                    gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
                                                                                    gm_b16_8 t114;
                                                                                    GM_ST(void *, (uint8_t *)&t114, (void *)(gm_sjiaitbr3bp01));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(9));
                                                                                    gm_f_package_string_rn5sliu_sso7d0d((void *)&gm_l46, (void *)NULL, cx, NULL, t113, t114);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                }
                                                                                uint8_t t115 = (uint8_t)!((((uint8_t *)&gm_l46))[0] != 0);
                                                                                if (t115) {
                                                                                } else {
                                                                                    gm_b16_8 t116 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l46) + 8));
                                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                    ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t116);
                                                                                    goto gm_fdone;
                                                                                }
                                                                                gm_b16_8 t117 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l46) + 8));
                                                                                gm_l17 = t117;
                                                                                {
                                                                                    gm_b16_8 t118 = gm_l11;
                                                                                    gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&t118));
                                                                                    gm_b16_8 t120;
                                                                                    GM_ST(void *, (uint8_t *)&t120, (void *)(gm_sf9ilivr4c86m));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(3));
                                                                                    gm_f_package_string_rn5sliu_sso7d0d((void *)&gm_l47, (void *)NULL, cx, NULL, t119, t120);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                }
                                                                                uint8_t t121 = (uint8_t)!((((uint8_t *)&gm_l47))[0] != 0);
                                                                                if (t121) {
                                                                                } else {
                                                                                    gm_b16_8 t122 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l47) + 8));
                                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                    ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t122);
                                                                                    goto gm_fdone;
                                                                                }
                                                                                gm_b16_8 t123 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l47) + 8));
                                                                                gm_l18 = t123;
                                                                            }
                                                                            gm_trqfvmjtt4sij t124;
                                                                            gm_f_list_epvducg_sso7d0d((void *)&t124, (void *)NULL, cx, NULL);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            F.l19 = t124;
                                                                            {
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t125 = gm_l11;
                                                                                        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
                                                                                        gm_b16_8 t127;
                                                                                        GM_ST(void *, (uint8_t *)&t127, (void *)(gm_skof48dte1s1o));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(12));
                                                                                        gm_f_find_2uh93hs((void *)&gm_l48, t126, t127);
                                                                                    }
                                                                                    uint8_t t128 = (uint8_t)((((uint8_t *)&gm_l48))[64] != 0);
                                                                                    if (!t128) {
                                                                                        goto gm_lb26;
                                                                                    }
                                                                                    {
                                                                                        memmove(((uint8_t *)&F.l20), ((uint8_t *)&gm_l48), 64);
                                                                                    }
                                                                                    {
                                                                                        {
                                                                                            uint8_t t129 = GM_LD(uint8_t, ((((uint8_t *)&F.l20) + 16) + 0));
                                                                                            uint8_t t130 = (uint8_t)(t129 == ((uint8_t)5ULL));
                                                                                            if (!t130) {
                                                                                                goto gm_lb28;
                                                                                            }
                                                                                            gm_b16_8 t131 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l20) + 16) + 8));
                                                                                            gm_l21 = t131;
                                                                                            gm_b16_8 t132 = gm_l21;
                                                                                            gm_l22 = t132;
                                                                                            gm_l23 = ((uint64_t)0ULL);
                                                                                            {
                                                                                                for (;;) {
                                                                                                    uint64_t t133 = gm_l23;
                                                                                                    uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                                                    uint8_t t135 = (t133 < t134);
                                                                                                    if (!t135) {
                                                                                                        goto gm_lb29;
                                                                                                    }
                                                                                                    {
                                                                                                        void * t136 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                                                                        uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                                                        uint64_t t138 = gm_l23;
                                                                                                        {
                                                                                                            {
                                                                                                                {
                                                                                                                    memmove(((uint8_t *)&F.l24), (((uint8_t *)t136) + (uintptr_t)t138 * 40), 40);
                                                                                                                }
                                                                                                                {
                                                                                                                    gm_ts70rdvc2i1hf t139 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)&F.l24));
                                                                                                                    gm_f_as_string_ueek2kh((void *)&gm_l49, &t139);
                                                                                                                }
                                                                                                                uint8_t t140 = (uint8_t)((((uint8_t *)&gm_l49))[16] != 0);
                                                                                                                if (t140) {
                                                                                                                    gm_b16_8 t141 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l49));
                                                                                                                    gm_l25 = t141;
                                                                                                                } else {
                                                                                                                    gm_b16_8 t142;
                                                                                                                    GM_ST(void *, (uint8_t *)&t142, (void *)(gm_s1b0nuksrh572));
                                                                                                                    GM_ST(uintptr_t, (uint8_t *)&t142 + 8, (uintptr_t)(28));
                                                                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                                                    ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t142);
                                                                                                                    goto gm_fdone;
                                                                                                                }
                                                                                                                void * t143 = (void *)((uint8_t *)&F.l19);
                                                                                                                gm_b16_8 t144 = gm_l25;
                                                                                                                gm_b0_1 t145 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t143, t144);
                                                                                                                if (gm_unw.kind) {
                                                                                                                    goto gm_lad;
                                                                                                                }
                                                                                                                goto gm_lb32;
                                                                                                            }
gm_lb33:;
                                                                                                            gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 306, 13);
                                                                                                        }
gm_lb32:;
                                                                                                    }
gm_lb31:;
                                                                                                    uint64_t t146 = gm_l23;
                                                                                                    uint64_t t147 = (uint64_t)((uint64_t)t146 + (uint64_t)((uint64_t)1ULL));
                                                                                                    gm_l23 = t147;
                                                                                                }
                                                                                            }
gm_lb29:;
                                                                                            goto gm_lb27;
                                                                                        }
gm_lb28:;
                                                                                        gm_b16_8 t148;
                                                                                        GM_ST(void *, (uint8_t *)&t148, (void *)(gm_sso1h04lhm0cu));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t148 + 8, (uintptr_t)(31));
                                                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                        ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t148);
                                                                                        goto gm_fdone;
                                                                                    }
gm_lb27:;
                                                                                    goto gm_lb25;
                                                                                }
gm_lb26:;
                                                                            }
gm_lb25:;
                                                                        }
                                                                        {
                                                                            memset(&gm_l26, 0, sizeof gm_l26);
                                                                            {
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t149 = gm_l11;
                                                                                        gm_b16_8 t150 = GM_LD(gm_b16_8, ((uint8_t *)&t149));
                                                                                        gm_b16_8 t151;
                                                                                        GM_ST(void *, (uint8_t *)&t151, (void *)(gm_sfvspsnv23gbt));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t151 + 8, (uintptr_t)(6));
                                                                                        gm_f_find_2uh93hs((void *)&gm_l50, t150, t151);
                                                                                    }
                                                                                    uint8_t t152 = (uint8_t)((((uint8_t *)&gm_l50))[64] != 0);
                                                                                    if (!t152) {
                                                                                        goto gm_lb35;
                                                                                    }
                                                                                    {
                                                                                        memmove(((uint8_t *)&F.l27), ((uint8_t *)&gm_l50), 64);
                                                                                    }
                                                                                    {
                                                                                        gm_ts70rdvc2i1hf t153 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l27) + 16));
                                                                                        gm_f_as_string_ueek2kh((void *)&gm_l26, &t153);
                                                                                    }
                                                                                    goto gm_lb34;
                                                                                }
gm_lb35:;
                                                                            }
gm_lb34:;
                                                                            memset(&gm_l28, 0, sizeof gm_l28);
                                                                            {
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t154 = gm_l11;
                                                                                        gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&t154));
                                                                                        gm_b16_8 t156;
                                                                                        GM_ST(void *, (uint8_t *)&t156, (void *)(gm_sla3alt5340mf));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(7));
                                                                                        gm_f_find_2uh93hs((void *)&gm_l51, t155, t156);
                                                                                    }
                                                                                    uint8_t t157 = (uint8_t)((((uint8_t *)&gm_l51))[64] != 0);
                                                                                    if (!t157) {
                                                                                        goto gm_lb37;
                                                                                    }
                                                                                    {
                                                                                        memmove(((uint8_t *)&F.l29), ((uint8_t *)&gm_l51), 64);
                                                                                    }
                                                                                    {
                                                                                        gm_ts70rdvc2i1hf t158 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l29) + 16));
                                                                                        gm_f_as_string_ueek2kh((void *)&gm_l28, &t158);
                                                                                    }
                                                                                    goto gm_lb36;
                                                                                }
gm_lb37:;
                                                                            }
gm_lb36:;
                                                                            gm_b16_8 t159 = gm_l11;
                                                                            gm_b16_8 t160 = GM_LD(gm_b16_8, ((uint8_t *)&t159));
                                                                            gm_b16_8 t161;
                                                                            GM_ST(void *, (uint8_t *)&t161, (void *)(gm_sius9pki5u4e3));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t161 + 8, (uintptr_t)(4));
                                                                            gm_f_package_string_rn5sliu_sso7d0d((void *)&gm_l52, (void *)NULL, cx, NULL, t160, t161);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            uint8_t t162 = (uint8_t)!((((uint8_t *)&gm_l52))[0] != 0);
                                                                            if (t162) {
                                                                            } else {
                                                                                gm_b16_8 t163 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 8));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t163);
                                                                                goto gm_fdone;
                                                                            }
                                                                            gm_b16_8 t164 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 8));
                                                                            gm_l30 = t164;
                                                                            gm_b16_8 t165 = gm_l11;
                                                                            gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)&t165));
                                                                            gm_b16_8 t167;
                                                                            GM_ST(void *, (uint8_t *)&t167, (void *)(gm_ssou2pjir6lie));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t167 + 8, (uintptr_t)(8));
                                                                            gm_f_package_string_rn5sliu_sso7d0d((void *)&gm_l53, (void *)NULL, cx, NULL, t166, t167);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            uint8_t t168 = (uint8_t)!((((uint8_t *)&gm_l53))[0] != 0);
                                                                            if (t168) {
                                                                            } else {
                                                                                gm_b16_8 t169 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t169);
                                                                                goto gm_fdone;
                                                                            }
                                                                            gm_b16_8 t170 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                                                                            gm_l31 = t170;
                                                                            gm_b16_8 t171 = gm_l30;
                                                                            gm_b16_8 t172 = gm_l15;
                                                                            gm_b16_8 t173 = gm_l17;
                                                                            gm_b16_8 t174 = gm_l18;
                                                                            gm_b16_8 t175 = gm_l31;
                                                                            gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                                                                            gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
                                                                            gm_th2lqbo77pvsc t178 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l26));
                                                                            gm_th2lqbo77pvsc t179 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l28));
                                                                            gm_th2lqbo77pvsc t180 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l13));
                                                                            gm_ts1nru0t7g7aj t181;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 0), t171);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 16), t172);
                                                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t181 + 32), t178);
                                                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t181 + 56), t179);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 80), t173);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 96), t174);
                                                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t181 + 112), t180);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 136), t175);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t181 + 152), t177);
                                                                            F.l32 = t181;
                                                                        }
                                                                        {
                                                                            void * t182 = (void *)((uint8_t *)&F.l32);
                                                                            gm_f_check_package_hgpf1l9_sso7d0d((void *)&gm_l54, (void *)NULL, cx, NULL, t182);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            uint8_t t183 = (uint8_t)!((((uint8_t *)&gm_l54))[0] != 0);
                                                                            if (t183) {
                                                                            } else {
                                                                                gm_b16_8 t184 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l54) + 8));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t184);
                                                                                goto gm_fdone;
                                                                            }
                                                                            void * t185 = (void *)((uint8_t *)&F.l3);
                                                                            gm_b0_1 t186 = gm_f_push_1htqqaf_sso7d0d((void *)NULL, cx, NULL, t185, &(*(gm_ts1nru0t7g7aj *)((uint8_t *)&F.l32)));
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            goto gm_lb11;
                                                                        }
                                                                    }
gm_lb12:;
                                                                }
                                                                {
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 284, 5);
                                                                }
                                                            }
gm_lb11:;
                                                        }
                                                    }
gm_lb10:;
                                                }
                                                {
                                                    uint64_t t187 = gm_l9;
                                                    uint64_t t188 = (uint64_t)((uint64_t)t187 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l9 = t188;
                                                }
                                            }
                                        }
gm_lb8:;
                                    }
                                    {
                                        gm_tin97tt4ud0s1 t189 = GM_LD(gm_tin97tt4ud0s1, ((uint8_t *)&F.l3));
                                        GM_ST(uint8_t, (uint8_t *)&gm_l39 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&gm_l39 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&gm_l39 + 4, 0);
                                        ((uint8_t *)&gm_l39)[0] = 0;
                                        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&gm_l39 + 8), t189);
                                        goto gm_lb6;
                                    }
                                }
gm_lb7:;
                            }
                            {
                                gm_b16_8 t190;
                                GM_ST(void *, (uint8_t *)&t190, (void *)(gm_skrj4540qohca));
                                GM_ST(uintptr_t, (uint8_t *)&t190 + 8, (uintptr_t)(36));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t190);
                                goto gm_fdone;
                                gm_l39 = GM_ZERO(gm_t62efos6ssciq);
                            }
                        }
gm_lb6:;
                    }
                    {
                        memmove(((uint8_t *)&gm_l35), ((uint8_t *)&gm_l39), 48);
                        goto gm_lb4;
                    }
                }
gm_lb5:;
            }
            {
                gm_b16_8 t191;
                GM_ST(void *, (uint8_t *)&t191, (void *)(gm_srehvgd1sod2m));
                GM_ST(uintptr_t, (uint8_t *)&t191 + 8, (uintptr_t)(17));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t191);
                goto gm_fdone;
                gm_l35 = GM_ZERO(gm_t62efos6ssciq);
            }
        }
gm_lb4:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l35), 48);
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
inline __attribute__((aligned(4))) void gm_f_read_lock_8pmv1su(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_read_lock_8pmv1su F;
    gm_b16_8 gm_l0; /* path */
    gm_toe5fmr3vvf4d gm_l1; /* e */
    gm_b16_8 gm_l2; /* data */
    gm_b16_8 gm_l3; /* e */
    GM_STACK_CHECK(&F, 693u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5uv522f0p612 gm_l5;
    gm_b16_8 gm_l6;
    gm_t62efos6ssciq gm_l7;
    {
        gm_b16_8 t2 = gm_l0;
        gm_f_read_all_r9rh9qd((void *)&gm_l5, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
        gm_l2 = t4;
    } else {
        gm_toe5fmr3vvf4d t5 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l5) + 8));
        gm_l1 = t5;
        gm_toe5fmr3vvf4d t6 = gm_l1;
        uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
        uint8_t t8 = (uint8_t)((t7 == ((uint8_t)0ULL)));
        gm_toe5fmr3vvf4d t9;
        GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)0ULL));
        if (t8) {
            gm_tv37d3dpt2opu t10;
            memset(&t10, 0, sizeof t10);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 0;
            GM_ST(gm_tv37d3dpt2opu, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t10);
            goto gm_fdone;
        }
        {
            gm_b16_8 t11 = gm_l0;
            gm_toe5fmr3vvf4d t12 = gm_l1;
            gm_b16_8 t13 = gm_f_read_message_6p6ba86((void *)NULL, cx, NULL, t12);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t14;
            GM_ST(gm_b16_8, ((uint8_t *)&t14 + 0), t11);
            GM_ST(gm_b16_8, ((uint8_t *)&t14 + 16), t13);
            gm_b16_8 t15 = gm_f_format_04pispc((void *)NULL, cx, NULL, &t14);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
            memset(&(*(gm_t074vrl1hb4f6 *)gm_out), 0, sizeof (*(gm_t074vrl1hb4f6 *)gm_out));
            ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t16);
            goto gm_fdone;
        }
    }
    gm_b16_8 t17 = gm_l2;
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
    gm_b16_8 t19 = gm_f_trim_fdrfe6i(t18);
    gm_l6 = t19;
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint8_t t21 = ((t20 == ((uint64_t)0ULL)));
    if (t21) {
        gm_tv37d3dpt2opu t22;
        memset(&t22, 0, sizeof t22);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 0;
        GM_ST(gm_tv37d3dpt2opu, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t22);
        goto gm_fdone;
    }
    {
        gm_b16_8 t23 = gm_l2;
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
        gm_f_parse_lock_87bbbka((void *)&gm_l7, (void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t25 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t25) {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l7) + 8), 40);
    } else {
        gm_b16_8 t26 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
        gm_l3 = t26;
        {
            gm_b16_8 t27 = gm_l0;
            gm_b16_8 t28 = gm_l3;
            gm_t6j6smj7qoctu t29;
            GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t27);
            GM_ST(gm_b16_8, ((uint8_t *)&t29 + 16), t28);
            gm_b16_8 t30 = gm_f_format_f6rro2t((void *)NULL, cx, NULL, &t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
            memset(&(*(gm_t074vrl1hb4f6 *)gm_out), 0, sizeof (*(gm_t074vrl1hb4f6 *)gm_out));
            ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t31);
            goto gm_fdone;
        }
    }
    {
        gm_tin97tt4ud0s1 t32 = GM_LD(gm_tin97tt4ud0s1, ((uint8_t *)&F.l4));
        gm_tv37d3dpt2opu t33;
        GM_ST(uint8_t, (uint8_t *)&t33 + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&t33 + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&t33 + 44, 0);
        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&t33), t32);
        ((uint8_t *)&t33)[40] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 0;
        GM_ST(gm_tv37d3dpt2opu, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t33);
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
inline __attribute__((aligned(4))) void gm_f_read_lock_8pmv1su_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_read_lock_8pmv1su F;
    gm_b16_8 gm_l0; /* path */
    gm_toe5fmr3vvf4d gm_l1; /* e */
    gm_b16_8 gm_l2; /* data */
    gm_b16_8 gm_l3; /* e */
    GM_STACK_CHECK(&F, 693u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5uv522f0p612 gm_l5;
    gm_b16_8 gm_l6;
    gm_t62efos6ssciq gm_l7;
    {
        gm_b16_8 t2 = gm_l0;
        gm_f_read_all_r9rh9qd_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
        gm_l2 = t4;
    } else {
        gm_toe5fmr3vvf4d t5 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l5) + 8));
        gm_l1 = t5;
        gm_toe5fmr3vvf4d t6 = gm_l1;
        uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
        uint8_t t8 = (uint8_t)((t7 == ((uint8_t)0ULL)));
        gm_toe5fmr3vvf4d t9;
        GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)0ULL));
        if (t8) {
            gm_tv37d3dpt2opu t10;
            memset(&t10, 0, sizeof t10);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 0;
            GM_ST(gm_tv37d3dpt2opu, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t10);
            goto gm_fdone;
        }
        {
            gm_b16_8 t11 = gm_l0;
            gm_toe5fmr3vvf4d t12 = gm_l1;
            gm_b16_8 t13 = gm_f_read_message_6p6ba86_sso7d0d((void *)NULL, cx, NULL, t12);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t14;
            GM_ST(gm_b16_8, ((uint8_t *)&t14 + 0), t11);
            GM_ST(gm_b16_8, ((uint8_t *)&t14 + 16), t13);
            gm_b16_8 t15 = gm_f_format_04pispc_sso7d0d((void *)NULL, cx, NULL, &t14);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
            memset(&(*(gm_t074vrl1hb4f6 *)gm_out), 0, sizeof (*(gm_t074vrl1hb4f6 *)gm_out));
            ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t16);
            goto gm_fdone;
        }
    }
    gm_b16_8 t17 = gm_l2;
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
    gm_b16_8 t19 = gm_f_trim_fdrfe6i(t18);
    gm_l6 = t19;
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint8_t t21 = ((t20 == ((uint64_t)0ULL)));
    if (t21) {
        gm_tv37d3dpt2opu t22;
        memset(&t22, 0, sizeof t22);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 0;
        GM_ST(gm_tv37d3dpt2opu, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t22);
        goto gm_fdone;
    }
    {
        gm_b16_8 t23 = gm_l2;
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
        gm_f_parse_lock_87bbbka_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t25 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t25) {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l7) + 8), 40);
    } else {
        gm_b16_8 t26 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
        gm_l3 = t26;
        {
            gm_b16_8 t27 = gm_l0;
            gm_b16_8 t28 = gm_l3;
            gm_t6j6smj7qoctu t29;
            GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t27);
            GM_ST(gm_b16_8, ((uint8_t *)&t29 + 16), t28);
            gm_b16_8 t30 = gm_f_format_f6rro2t_sso7d0d((void *)NULL, cx, NULL, &t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
            memset(&(*(gm_t074vrl1hb4f6 *)gm_out), 0, sizeof (*(gm_t074vrl1hb4f6 *)gm_out));
            ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t31);
            goto gm_fdone;
        }
    }
    {
        gm_tin97tt4ud0s1 t32 = GM_LD(gm_tin97tt4ud0s1, ((uint8_t *)&F.l4));
        gm_tv37d3dpt2opu t33;
        GM_ST(uint8_t, (uint8_t *)&t33 + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&t33 + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&t33 + 44, 0);
        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&t33), t32);
        ((uint8_t *)&t33)[40] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 0;
        GM_ST(gm_tv37d3dpt2opu, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t33);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_render_lock_bj7rst0(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_render_lock_bj7rst0 F;
    void * gm_l0; /* l */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l9; /* source */
    gm_b16_8 gm_l10; /* s */
    gm_b16_8 gm_l11; /* a */
    gm_b16_8 gm_l12; /* v */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_b16_8 gm_l16; /* d */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    gm_b16_8 gm_l21; /* d */
    GM_STACK_CHECK(&F, 1754u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf1bjg81u0glv gm_l22;
    {
        gm_trqfvmjtt4sij t30;
        gm_f_list_pfs7ocg((void *)&t30, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t30;
    }
    void * t31 = gm_l0;
    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)t31));
    gm_l2 = t32;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t33 = gm_l3;
            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t35 = (t33 < t34);
            if (!t35) {
                goto gm_lb1;
            }
            {
                void * t36 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t38 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t36) + (uintptr_t)t38 * 168), 168);
                        }
                        {
                            void * t39 = (void *)((uint8_t *)&F.l1);
                            gm_b0_1 t40 = gm_f_push_1htqqaf((void *)NULL, cx, NULL, t39, &(*(gm_ts1nru0t7g7aj *)((uint8_t *)&F.l4)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 211, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t41 = gm_l3;
            uint64_t t42 = (uint64_t)((uint64_t)t41 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t42;
        }
    }
gm_lb1:;
    gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_closure t44 = ((gm_closure){GM_PTR_TAG(((void *)gm_f_package_less_4m46djp)), NULL, cx});
    gm_f_sort_by_2q4cr01(t43, t44);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_trqfvmjtt4sij t45;
        gm_f_list_uvfu1k1((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t45;
    }
    void * t46 = (void *)((uint8_t *)&F.l5);
    gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)gm_cduv4b53gs5));
    gm_tnpifv20irnph t48;
    GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t47);
    gm_b0_1 t49 = gm_f_write_5cc70a8((void *)NULL, cx, NULL, t46, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_l6 = t50;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t51 = gm_l7;
            uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t53 = (t51 < t52);
            if (!t53) {
                goto gm_lb6;
            }
            {
                void * t54 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t56 = gm_l7;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l8), (((uint8_t *)t54) + (uintptr_t)t56 * 168), 168);
                        }
                        void * t57 = (void *)((uint8_t *)&F.l5);
                        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                        gm_b16_8 t59 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t58);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t60;
                        GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t59);
                        gm_b0_1 t61 = gm_f_write_g32vbf8((void *)NULL, cx, NULL, t57, t60);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t62 = (void *)((uint8_t *)&F.l8);
                        uint8_t t63 = gm_f_is_archive_vibcvpj(t62);
                        if (t63) {
                            gm_b16_8 t64 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 16));
                            gm_l9 = t64;
                        } else {
                            gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 16));
                            gm_tnpifv20irnph t66;
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 0), t65);
                            gm_b16_8 t67 = gm_f_format_484p9e9((void *)NULL, cx, NULL, t66);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
                            gm_l9 = t68;
                        }
                        void * t69 = (void *)((uint8_t *)&F.l5);
                        gm_b16_8 t70 = gm_l9;
                        gm_b16_8 t71 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t70);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t72;
                        GM_ST(gm_b16_8, ((uint8_t *)&t72 + 0), t71);
                        gm_b0_1 t73 = gm_f_write_vt977k2((void *)NULL, cx, NULL, t69, t72);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            {
                                uint8_t t74 = (uint8_t)(((((uint8_t *)&F.l8) + 32))[16] != 0);
                                if (!t74) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t75 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 32));
                                gm_l10 = t75;
                                void * t76 = (void *)((uint8_t *)&F.l5);
                                gm_b16_8 t77 = gm_l10;
                                gm_b16_8 t78 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t77);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t79;
                                GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t78);
                                gm_b0_1 t80 = gm_f_write_90msg31((void *)NULL, cx, NULL, t76, t79);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        {
                            {
                                uint8_t t81 = (uint8_t)(((((uint8_t *)&F.l8) + 112))[16] != 0);
                                if (!t81) {
                                    goto gm_lb14;
                                }
                                gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 112));
                                gm_l11 = t82;
                                void * t83 = (void *)((uint8_t *)&F.l5);
                                gm_b16_8 t84 = gm_l11;
                                gm_b16_8 t85 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t84);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t86;
                                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 0), t85);
                                gm_b0_1 t87 = gm_f_write_dp2uuhb((void *)NULL, cx, NULL, t83, t86);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                            {
                                {
                                    uint8_t t88 = (uint8_t)(((((uint8_t *)&F.l8) + 56))[16] != 0);
                                    if (!t88) {
                                        goto gm_lb16;
                                    }
                                    gm_b16_8 t89 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 56));
                                    gm_l12 = t89;
                                    void * t90 = (void *)((uint8_t *)&F.l5);
                                    gm_b16_8 t91 = gm_l12;
                                    gm_b16_8 t92 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t91);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tnpifv20irnph t93;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t92);
                                    gm_b0_1 t94 = gm_f_write_u8qima9((void *)NULL, cx, NULL, t90, t93);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb15;
                                }
gm_lb16:;
                            }
gm_lb15:;
                            void * t95 = (void *)((uint8_t *)&F.l5);
                            gm_b16_8 t96 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 80));
                            gm_b16_8 t97 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t96);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t98;
                            GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t97);
                            gm_b0_1 t99 = gm_f_write_m0brg2a((void *)NULL, cx, NULL, t95, t98);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t100 = (void *)((uint8_t *)&F.l5);
                            gm_b16_8 t101 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 96));
                            gm_b16_8 t102 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t101);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t103;
                            GM_ST(gm_b16_8, ((uint8_t *)&t103 + 0), t102);
                            gm_b0_1 t104 = gm_f_write_894ocpq((void *)NULL, cx, NULL, t100, t103);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb13:;
                        void * t105 = (void *)((uint8_t *)&F.l5);
                        gm_b16_8 t106 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 136));
                        gm_b16_8 t107 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t106);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t108;
                        GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t107);
                        gm_b0_1 t109 = gm_f_write_rv9cdbb((void *)NULL, cx, NULL, t105, t108);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            gm_trqfvmjtt4sij t110;
                            gm_f_list_epvducg((void *)&t110, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l13 = t110;
                        }
                        gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 152));
                        gm_l14 = t111;
                        gm_l15 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t112 = gm_l15;
                                uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                uint8_t t114 = (t112 < t113);
                                if (!t114) {
                                    goto gm_lb17;
                                }
                                {
                                    void * t115 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint64_t t117 = gm_l15;
                                    {
                                        {
                                            gm_b16_8 t118 = GM_LD(gm_b16_8, (((uint8_t *)t115) + (uintptr_t)t117 * 16));
                                            gm_l16 = t118;
                                            void * t119 = (void *)((uint8_t *)&F.l13);
                                            gm_b16_8 t120 = gm_l16;
                                            gm_b0_1 t121 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t119, t120);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb20;
                                        }
gm_lb21:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 229, 9);
                                    }
gm_lb20:;
                                }
gm_lb19:;
                                uint64_t t122 = gm_l15;
                                uint64_t t123 = (uint64_t)((uint64_t)t122 + (uint64_t)((uint64_t)1ULL));
                                gm_l15 = t123;
                            }
                        }
gm_lb17:;
                        gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                        gm_f_sort_skeree7(t124);
                        {
                            gm_trqfvmjtt4sij t125;
                            gm_f_list_epvducg((void *)&t125, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l17 = t125;
                        }
                        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                        gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&t126));
                        gm_l18 = t127;
                        gm_l19 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t128 = gm_l19;
                                uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                uint8_t t130 = (t128 < t129);
                                if (!t130) {
                                    goto gm_lb22;
                                }
                                {
                                    uint64_t t131 = gm_l19;
                                    void * t132 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                    uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                    uint64_t t134 = gm_l19;
                                    gm_b16_8 t135 = GM_LD(gm_b16_8, (((uint8_t *)t132) + (uintptr_t)t134 * 16));
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l22 + 0), t131);
                                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l22 + 8), t135);
                                    {
                                        {
                                            uint64_t t136 = GM_LD(uint64_t, ((uint8_t *)&gm_l22));
                                            gm_l20 = t136;
                                            gm_b16_8 t137 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l22) + 8));
                                            gm_l21 = t137;
                                            {
                                                {
                                                    uint64_t t138 = gm_l20;
                                                    uint8_t t139 = (t138 > ((uint64_t)0ULL));
                                                    if (!t139) {
                                                        goto gm_lb28;
                                                    }
                                                    void * t140 = GM_LD(void *, ((uint8_t *)&F.l13));
                                                    uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 8));
                                                    uint64_t t142 = gm_l20;
                                                    uint64_t x145 = t142;
                                                    uint64_t r143 = (uint64_t)(x145 - ((uint64_t)1ULL)); bool o144 = r143 > x145;
                                                    if (o144) gm_trap("integer overflow in `-`", gm_srcu4ee17t4impf, 233, 31);
                                                    uint64_t t146 = r143;
                                                    if ((uintptr_t)t146 >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)t146, t141, gm_srcu4ee17t4impf, 233, 26);
                                                    gm_b16_8 t147 = GM_LD(gm_b16_8, (((uint8_t *)t140) + (uintptr_t)t146 * 16));
                                                    gm_b16_8 t148 = gm_l21;
                                                    uint8_t t149 = (gm_eq0iqiubfm7e(((uint8_t *)&t147), ((uint8_t *)&t148)));
                                                    if (!t149) {
                                                        goto gm_lb28;
                                                    }
                                                    goto gm_lb24;
                                                }
gm_lb28:;
                                            }
gm_lb27:;
                                            void * t150 = (void *)((uint8_t *)&F.l17);
                                            gm_b16_8 t151 = gm_l21;
                                            gm_b16_8 t152 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t151);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t153 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t150, t152);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb25;
                                        }
gm_lb26:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 232, 9);
                                    }
gm_lb25:;
                                }
gm_lb24:;
                                uint64_t t154 = gm_l19;
                                uint64_t t155 = (uint64_t)((uint64_t)t154 + (uint64_t)((uint64_t)1ULL));
                                gm_l19 = t155;
                            }
                        }
gm_lb22:;
                        void * t156 = (void *)((uint8_t *)&F.l5);
                        gm_b16_8 t157 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                        gm_b16_8 t158 = GM_LD(gm_b16_8, ((uint8_t *)&t157));
                        gm_b16_8 t159;
                        GM_ST(void *, (uint8_t *)&t159, (void *)(gm_sg5gdnrith2i6));
                        GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(2));
                        gm_b16_8 t160 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t158, t159);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t161;
                        GM_ST(gm_b16_8, ((uint8_t *)&t161 + 0), t160);
                        gm_b0_1 t162 = gm_f_write_tlurko4((void *)NULL, cx, NULL, t156, t161);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 215, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t163 = gm_l7;
            uint64_t t164 = (uint64_t)((uint64_t)t163 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t164;
        }
    }
gm_lb6:;
    gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)&t165));
    F.ret = t166;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_render_lock_bj7rst0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_render_lock_bj7rst0 F;
    void * gm_l0; /* l */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l9; /* source */
    gm_b16_8 gm_l10; /* s */
    gm_b16_8 gm_l11; /* a */
    gm_b16_8 gm_l12; /* v */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_b16_8 gm_l16; /* d */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    gm_b16_8 gm_l21; /* d */
    GM_STACK_CHECK(&F, 1754u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf1bjg81u0glv gm_l22;
    {
        gm_trqfvmjtt4sij t30;
        gm_f_list_pfs7ocg_sso7d0d((void *)&t30, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t30;
    }
    void * t31 = gm_l0;
    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)t31));
    gm_l2 = t32;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t33 = gm_l3;
            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t35 = (t33 < t34);
            if (!t35) {
                goto gm_lb1;
            }
            {
                void * t36 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t38 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t36) + (uintptr_t)t38 * 168), 168);
                        }
                        {
                            void * t39 = (void *)((uint8_t *)&F.l1);
                            gm_b0_1 t40 = gm_f_push_1htqqaf_sso7d0d((void *)NULL, cx, NULL, t39, &(*(gm_ts1nru0t7g7aj *)((uint8_t *)&F.l4)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 211, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t41 = gm_l3;
            uint64_t t42 = (uint64_t)((uint64_t)t41 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t42;
        }
    }
gm_lb1:;
    gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_closure t44 = ((gm_closure){GM_PTR_TAG(((void *)gm_f_package_less_4m46djp)), NULL, cx});
    gm_f_sort_by_2q4cr01(t43, t44);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_trqfvmjtt4sij t45;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t45;
    }
    void * t46 = (void *)((uint8_t *)&F.l5);
    gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)gm_cduv4b53gs5));
    gm_tnpifv20irnph t48;
    GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t47);
    gm_b0_1 t49 = gm_f_write_5cc70a8_sso7d0d((void *)NULL, cx, NULL, t46, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_l6 = t50;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t51 = gm_l7;
            uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t53 = (t51 < t52);
            if (!t53) {
                goto gm_lb6;
            }
            {
                void * t54 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t56 = gm_l7;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l8), (((uint8_t *)t54) + (uintptr_t)t56 * 168), 168);
                        }
                        void * t57 = (void *)((uint8_t *)&F.l5);
                        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                        gm_b16_8 t59 = gm_f_toml_string_cagbrmp_sso7d0d((void *)NULL, cx, NULL, t58);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t60;
                        GM_ST(gm_b16_8, ((uint8_t *)&t60 + 0), t59);
                        gm_b0_1 t61 = gm_f_write_g32vbf8_sso7d0d((void *)NULL, cx, NULL, t57, t60);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t62 = (void *)((uint8_t *)&F.l8);
                        uint8_t t63 = gm_f_is_archive_vibcvpj(t62);
                        if (t63) {
                            gm_b16_8 t64 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 16));
                            gm_l9 = t64;
                        } else {
                            gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 16));
                            gm_tnpifv20irnph t66;
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 0), t65);
                            gm_b16_8 t67 = gm_f_format_484p9e9_sso7d0d((void *)NULL, cx, NULL, t66);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
                            gm_l9 = t68;
                        }
                        void * t69 = (void *)((uint8_t *)&F.l5);
                        gm_b16_8 t70 = gm_l9;
                        gm_b16_8 t71 = gm_f_toml_string_cagbrmp_sso7d0d((void *)NULL, cx, NULL, t70);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t72;
                        GM_ST(gm_b16_8, ((uint8_t *)&t72 + 0), t71);
                        gm_b0_1 t73 = gm_f_write_vt977k2_sso7d0d((void *)NULL, cx, NULL, t69, t72);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            {
                                uint8_t t74 = (uint8_t)(((((uint8_t *)&F.l8) + 32))[16] != 0);
                                if (!t74) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t75 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 32));
                                gm_l10 = t75;
                                void * t76 = (void *)((uint8_t *)&F.l5);
                                gm_b16_8 t77 = gm_l10;
                                gm_b16_8 t78 = gm_f_toml_string_cagbrmp_sso7d0d((void *)NULL, cx, NULL, t77);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t79;
                                GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t78);
                                gm_b0_1 t80 = gm_f_write_90msg31_sso7d0d((void *)NULL, cx, NULL, t76, t79);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        {
                            {
                                uint8_t t81 = (uint8_t)(((((uint8_t *)&F.l8) + 112))[16] != 0);
                                if (!t81) {
                                    goto gm_lb14;
                                }
                                gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 112));
                                gm_l11 = t82;
                                void * t83 = (void *)((uint8_t *)&F.l5);
                                gm_b16_8 t84 = gm_l11;
                                gm_b16_8 t85 = gm_f_toml_string_cagbrmp_sso7d0d((void *)NULL, cx, NULL, t84);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t86;
                                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 0), t85);
                                gm_b0_1 t87 = gm_f_write_dp2uuhb_sso7d0d((void *)NULL, cx, NULL, t83, t86);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                            {
                                {
                                    uint8_t t88 = (uint8_t)(((((uint8_t *)&F.l8) + 56))[16] != 0);
                                    if (!t88) {
                                        goto gm_lb16;
                                    }
                                    gm_b16_8 t89 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 56));
                                    gm_l12 = t89;
                                    void * t90 = (void *)((uint8_t *)&F.l5);
                                    gm_b16_8 t91 = gm_l12;
                                    gm_b16_8 t92 = gm_f_toml_string_cagbrmp_sso7d0d((void *)NULL, cx, NULL, t91);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tnpifv20irnph t93;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t92);
                                    gm_b0_1 t94 = gm_f_write_u8qima9_sso7d0d((void *)NULL, cx, NULL, t90, t93);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb15;
                                }
gm_lb16:;
                            }
gm_lb15:;
                            void * t95 = (void *)((uint8_t *)&F.l5);
                            gm_b16_8 t96 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 80));
                            gm_b16_8 t97 = gm_f_toml_string_cagbrmp_sso7d0d((void *)NULL, cx, NULL, t96);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t98;
                            GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t97);
                            gm_b0_1 t99 = gm_f_write_m0brg2a_sso7d0d((void *)NULL, cx, NULL, t95, t98);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t100 = (void *)((uint8_t *)&F.l5);
                            gm_b16_8 t101 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 96));
                            gm_b16_8 t102 = gm_f_toml_string_cagbrmp_sso7d0d((void *)NULL, cx, NULL, t101);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t103;
                            GM_ST(gm_b16_8, ((uint8_t *)&t103 + 0), t102);
                            gm_b0_1 t104 = gm_f_write_894ocpq_sso7d0d((void *)NULL, cx, NULL, t100, t103);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb13:;
                        void * t105 = (void *)((uint8_t *)&F.l5);
                        gm_b16_8 t106 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 136));
                        gm_b16_8 t107 = gm_f_toml_string_cagbrmp_sso7d0d((void *)NULL, cx, NULL, t106);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t108;
                        GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t107);
                        gm_b0_1 t109 = gm_f_write_rv9cdbb_sso7d0d((void *)NULL, cx, NULL, t105, t108);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            gm_trqfvmjtt4sij t110;
                            gm_f_list_epvducg_sso7d0d((void *)&t110, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l13 = t110;
                        }
                        gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 152));
                        gm_l14 = t111;
                        gm_l15 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t112 = gm_l15;
                                uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                uint8_t t114 = (t112 < t113);
                                if (!t114) {
                                    goto gm_lb17;
                                }
                                {
                                    void * t115 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint64_t t117 = gm_l15;
                                    {
                                        {
                                            gm_b16_8 t118 = GM_LD(gm_b16_8, (((uint8_t *)t115) + (uintptr_t)t117 * 16));
                                            gm_l16 = t118;
                                            void * t119 = (void *)((uint8_t *)&F.l13);
                                            gm_b16_8 t120 = gm_l16;
                                            gm_b0_1 t121 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t119, t120);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb20;
                                        }
gm_lb21:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 229, 9);
                                    }
gm_lb20:;
                                }
gm_lb19:;
                                uint64_t t122 = gm_l15;
                                uint64_t t123 = (uint64_t)((uint64_t)t122 + (uint64_t)((uint64_t)1ULL));
                                gm_l15 = t123;
                            }
                        }
gm_lb17:;
                        gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                        gm_f_sort_skeree7(t124);
                        {
                            gm_trqfvmjtt4sij t125;
                            gm_f_list_epvducg_sso7d0d((void *)&t125, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l17 = t125;
                        }
                        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                        gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&t126));
                        gm_l18 = t127;
                        gm_l19 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t128 = gm_l19;
                                uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                uint8_t t130 = (t128 < t129);
                                if (!t130) {
                                    goto gm_lb22;
                                }
                                {
                                    uint64_t t131 = gm_l19;
                                    void * t132 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                    uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                    uint64_t t134 = gm_l19;
                                    gm_b16_8 t135 = GM_LD(gm_b16_8, (((uint8_t *)t132) + (uintptr_t)t134 * 16));
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l22 + 0), t131);
                                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l22 + 8), t135);
                                    {
                                        {
                                            uint64_t t136 = GM_LD(uint64_t, ((uint8_t *)&gm_l22));
                                            gm_l20 = t136;
                                            gm_b16_8 t137 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l22) + 8));
                                            gm_l21 = t137;
                                            {
                                                {
                                                    uint64_t t138 = gm_l20;
                                                    uint8_t t139 = (t138 > ((uint64_t)0ULL));
                                                    if (!t139) {
                                                        goto gm_lb28;
                                                    }
                                                    void * t140 = GM_LD(void *, ((uint8_t *)&F.l13));
                                                    uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 8));
                                                    uint64_t t142 = gm_l20;
                                                    uint64_t x145 = t142;
                                                    uint64_t r143 = (uint64_t)(x145 - ((uint64_t)1ULL)); bool o144 = r143 > x145;
                                                    if (o144) gm_trap("integer overflow in `-`", gm_srcu4ee17t4impf, 233, 31);
                                                    uint64_t t146 = r143;
                                                    if ((uintptr_t)t146 >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)t146, t141, gm_srcu4ee17t4impf, 233, 26);
                                                    gm_b16_8 t147 = GM_LD(gm_b16_8, (((uint8_t *)t140) + (uintptr_t)t146 * 16));
                                                    gm_b16_8 t148 = gm_l21;
                                                    uint8_t t149 = (gm_eq0iqiubfm7e(((uint8_t *)&t147), ((uint8_t *)&t148)));
                                                    if (!t149) {
                                                        goto gm_lb28;
                                                    }
                                                    goto gm_lb24;
                                                }
gm_lb28:;
                                            }
gm_lb27:;
                                            void * t150 = (void *)((uint8_t *)&F.l17);
                                            gm_b16_8 t151 = gm_l21;
                                            gm_b16_8 t152 = gm_f_toml_string_cagbrmp_sso7d0d((void *)NULL, cx, NULL, t151);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t153 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t150, t152);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb25;
                                        }
gm_lb26:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 232, 9);
                                    }
gm_lb25:;
                                }
gm_lb24:;
                                uint64_t t154 = gm_l19;
                                uint64_t t155 = (uint64_t)((uint64_t)t154 + (uint64_t)((uint64_t)1ULL));
                                gm_l19 = t155;
                            }
                        }
gm_lb22:;
                        void * t156 = (void *)((uint8_t *)&F.l5);
                        gm_b16_8 t157 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                        gm_b16_8 t158 = GM_LD(gm_b16_8, ((uint8_t *)&t157));
                        gm_b16_8 t159;
                        GM_ST(void *, (uint8_t *)&t159, (void *)(gm_sg5gdnrith2i6));
                        GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(2));
                        gm_b16_8 t160 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t158, t159);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t161;
                        GM_ST(gm_b16_8, ((uint8_t *)&t161 + 0), t160);
                        gm_b0_1 t162 = gm_f_write_tlurko4_sso7d0d((void *)NULL, cx, NULL, t156, t161);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 215, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t163 = gm_l7;
            uint64_t t164 = (uint64_t)((uint64_t)t163 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t164;
        }
    }
gm_lb6:;
    gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)&t165));
    F.ret = t166;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_csr3mh7spg80kh gm_f_string_metrics_otdg4n0(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_string_metrics_otdg4n0 F;
    gm_b16_8 gm_l0; /* s */
    gm_t5ogmjn0ml54c gm_l1; /* m */
    uint32_t gm_l2; /* singles */
    uint32_t gm_l3; /* doubles */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint8_t gm_l6; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l7;
    gm_t5ogmjn0ml54c t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 11, 0);
    GM_ST(uint32_t, ((uint8_t *)&t9 + 0), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t9 + 4), ((uint32_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t9 + 8), ((uint8_t)0));
    GM_ST(uint8_t, ((uint8_t *)&t9 + 9), ((uint8_t)0));
    GM_ST(uint8_t, ((uint8_t *)&t9 + 10), ((uint8_t)0));
    gm_l1 = t9;
    gm_l2 = ((uint32_t)0ULL);
    gm_l3 = ((uint32_t)0ULL);
    gm_b16_8 t10 = gm_l0;
    gm_l4 = t10;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l5;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t16 = gm_l5;
                {
                    {
                        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
                        gm_l6 = t17;
                        uint8_t t18 = gm_l6;
                        uint8_t t19 = ((t18 == ((uint8_t)39ULL)));
                        if (t19) {
                            uint32_t t20 = gm_l2;
                            uint32_t r21; bool o22 = __builtin_add_overflow(t20, ((uint32_t)1ULL), &r21);
                            if (o22) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 115, 13);
                            uint32_t t23 = r21;
                            gm_l2 = t23;
                            uint32_t t24 = gm_l2;
                            uint32_t t25 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
                            uint8_t t26 = (t24 > t25);
                            if (t26) {
                                uint32_t t27 = gm_l2;
                                GM_ST(uint32_t, ((uint8_t *)&gm_l1), t27);
                            }
                        } else {
                            gm_l2 = ((uint32_t)0ULL);
                        }
                        uint8_t t28 = gm_l6;
                        uint8_t t29 = ((t28 == ((uint8_t)34ULL)));
                        if (t29) {
                            uint32_t t30 = gm_l3;
                            uint32_t r31; bool o32 = __builtin_add_overflow(t30, ((uint32_t)1ULL), &r31);
                            if (o32) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 121, 13);
                            uint32_t t33 = r31;
                            gm_l3 = t33;
                            uint32_t t34 = gm_l3;
                            uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
                            uint8_t t36 = (t34 > t35);
                            if (t36) {
                                uint32_t t37 = gm_l3;
                                GM_ST(uint32_t, (((uint8_t *)&gm_l1) + 4), t37);
                            }
                        } else {
                            gm_l3 = ((uint32_t)0ULL);
                        }
                        uint8_t t38 = gm_l6;
                        uint8_t t39 = ((t38 == ((uint8_t)92ULL)));
                        if (t39) {
                            GM_ST(uint8_t, (((uint8_t *)&gm_l1) + 9), ((uint8_t)1));
                        } else {
                            uint8_t t40 = gm_l6;
                            uint8_t t41 = ((t40 == ((uint8_t)10ULL)));
                            if (t41) {
                                GM_ST(uint8_t, (((uint8_t *)&gm_l1) + 10), ((uint8_t)1));
                            } else {
                                {
                                    {
                                        uint8_t t42 = gm_l6;
                                        uint8_t t43 = (!(t42 == ((uint8_t)9ULL)));
                                        if (!t43) {
                                            goto gm_lb7;
                                        }
                                        uint8_t t44 = gm_l6;
                                        uint8_t t45 = (t44 <= ((uint8_t)31ULL));
                                        if (t45) {
                                            gm_l7 = ((uint8_t)1);
                                        } else {
                                            uint8_t t46 = gm_l6;
                                            uint8_t t47 = ((t46 == ((uint8_t)127ULL)));
                                            gm_l7 = t47;
                                        }
                                        uint8_t t48 = gm_l7;
                                        if (!t48) {
                                            goto gm_lb7;
                                        }
                                        GM_ST(uint8_t, (((uint8_t *)&gm_l1) + 8), ((uint8_t)1));
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                }
gm_lb6:;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 113, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t49 = gm_l5;
            uint64_t t50 = (uint64_t)((uint64_t)t49 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t50;
        }
    }
gm_lb1:;
    gm_t5ogmjn0ml54c t51 = gm_l1;
    F.ret = t51;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csr3mh7spg80kh, F.ret);
gm_fprop:
    return GM_CONV(gm_csr3mh7spg80kh, F.ret);
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_toml_string_cagbrmp(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_toml_string_cagbrmp F;
    gm_b16_8 gm_l0; /* s */
    gm_t5ogmjn0ml54c gm_l1; /* m */
    GM_STACK_CHECK(&F, 506u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_b16_8 gm_l10;
    gm_b16_8 gm_l11;
    gm_b16_8 t2 = gm_l0;
    gm_t5ogmjn0ml54c t3 = GM_CONV(gm_t5ogmjn0ml54c, gm_f_string_metrics_otdg4n0(t2));
    gm_l1 = t3;
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 8));
    if (t4) {
        gm_l4 = ((uint8_t)1);
    } else {
        uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 9));
        gm_l4 = t5;
    }
    uint8_t t6 = gm_l4;
    if (t6) {
        gm_l3 = ((uint8_t)1);
    } else {
        uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
        uint8_t t8 = (t7 > ((uint32_t)0ULL));
        gm_l3 = t8;
    }
    uint8_t t9 = gm_l3;
    if (t9) {
        gm_l2 = ((uint8_t)1);
    } else {
        uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 10));
        gm_l2 = t10;
    }
    uint8_t t11 = gm_l2;
    uint8_t t12 = (uint8_t)!t11;
    if (t12) {
        gm_b16_8 t13 = gm_l0;
        gm_b16_8 t14 = gm_f_basic_string_3q58uai((void *)NULL, cx, NULL, t13, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t14;
        goto gm_fret;
    }
    uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 8));
    if (t15) {
        gm_l6 = ((uint8_t)1);
    } else {
        uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        uint8_t t17 = (t16 > ((uint32_t)0ULL));
        gm_l6 = t17;
    }
    uint8_t t18 = gm_l6;
    if (t18) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 10));
        gm_l5 = t19;
    }
    uint8_t t20 = gm_l5;
    uint8_t t21 = (uint8_t)!t20;
    if (t21) {
        gm_b16_8 t22 = gm_l0;
        gm_tnpifv20irnph t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t22);
        gm_b16_8 t24 = gm_f_format_3aass3a((void *)NULL, cx, NULL, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        F.ret = t25;
        goto gm_fret;
    }
    uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 8));
    if (t26) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 9));
        gm_l8 = t27;
    }
    uint8_t t28 = gm_l8;
    if (t28) {
        gm_l7 = ((uint8_t)1);
    } else {
        uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
        uint8_t t30 = (t29 > ((uint32_t)2ULL));
        gm_l7 = t30;
    }
    uint8_t t31 = gm_l7;
    uint8_t t32 = (uint8_t)!t31;
    if (t32) {
        gm_b16_8 t33 = gm_l0;
        gm_b16_8 t34 = gm_f_basic_string_ml_n90kq9h((void *)NULL, cx, NULL, t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t34;
        goto gm_fret;
    }
    uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 8));
    if (t35) {
        gm_l9 = ((uint8_t)1);
    } else {
        uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        uint8_t t37 = (t36 > ((uint32_t)2ULL));
        gm_l9 = t37;
    }
    uint8_t t38 = gm_l9;
    uint8_t t39 = (uint8_t)!t38;
    if (t39) {
        uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 10));
        if (t40) {
            gm_b16_8 t41;
            GM_ST(void *, (uint8_t *)&t41, (void *)(gm_so514oj5nbhcu));
            GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(1));
            gm_l10 = t41;
        } else {
            gm_b16_8 t42;
            GM_ST(void *, (uint8_t *)&t42, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(0));
            gm_l10 = t42;
        }
        gm_b16_8 t43 = gm_l10;
        gm_b16_8 t44 = gm_l0;
        gm_t6j6smj7qoctu t45;
        GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t43);
        GM_ST(gm_b16_8, ((uint8_t *)&t45 + 16), t44);
        gm_b16_8 t46 = gm_f_format_g9g5b0g((void *)NULL, cx, NULL, &t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
        F.ret = t47;
        goto gm_fret;
    }
    uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 10));
    if (t48) {
        gm_b16_8 t49 = gm_l0;
        gm_b16_8 t50 = gm_f_basic_string_ml_n90kq9h((void *)NULL, cx, NULL, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t50;
    } else {
        gm_b16_8 t51 = gm_l0;
        gm_b16_8 t52 = gm_f_basic_string_3q58uai((void *)NULL, cx, NULL, t51, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t52;
    }
    gm_b16_8 t53 = gm_l11;
    F.ret = t53;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_toml_string_cagbrmp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_toml_string_cagbrmp F;
    gm_b16_8 gm_l0; /* s */
    gm_t5ogmjn0ml54c gm_l1; /* m */
    GM_STACK_CHECK(&F, 506u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_b16_8 gm_l10;
    gm_b16_8 gm_l11;
    gm_b16_8 t2 = gm_l0;
    gm_t5ogmjn0ml54c t3 = GM_CONV(gm_t5ogmjn0ml54c, gm_f_string_metrics_otdg4n0(t2));
    gm_l1 = t3;
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 8));
    if (t4) {
        gm_l4 = ((uint8_t)1);
    } else {
        uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 9));
        gm_l4 = t5;
    }
    uint8_t t6 = gm_l4;
    if (t6) {
        gm_l3 = ((uint8_t)1);
    } else {
        uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
        uint8_t t8 = (t7 > ((uint32_t)0ULL));
        gm_l3 = t8;
    }
    uint8_t t9 = gm_l3;
    if (t9) {
        gm_l2 = ((uint8_t)1);
    } else {
        uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 10));
        gm_l2 = t10;
    }
    uint8_t t11 = gm_l2;
    uint8_t t12 = (uint8_t)!t11;
    if (t12) {
        gm_b16_8 t13 = gm_l0;
        gm_b16_8 t14 = gm_f_basic_string_3q58uai_sso7d0d((void *)NULL, cx, NULL, t13, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t14;
        goto gm_fret;
    }
    uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 8));
    if (t15) {
        gm_l6 = ((uint8_t)1);
    } else {
        uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        uint8_t t17 = (t16 > ((uint32_t)0ULL));
        gm_l6 = t17;
    }
    uint8_t t18 = gm_l6;
    if (t18) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 10));
        gm_l5 = t19;
    }
    uint8_t t20 = gm_l5;
    uint8_t t21 = (uint8_t)!t20;
    if (t21) {
        gm_b16_8 t22 = gm_l0;
        gm_tnpifv20irnph t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t22);
        gm_b16_8 t24 = gm_f_format_3aass3a_sso7d0d((void *)NULL, cx, NULL, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        F.ret = t25;
        goto gm_fret;
    }
    uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 8));
    if (t26) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 9));
        gm_l8 = t27;
    }
    uint8_t t28 = gm_l8;
    if (t28) {
        gm_l7 = ((uint8_t)1);
    } else {
        uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
        uint8_t t30 = (t29 > ((uint32_t)2ULL));
        gm_l7 = t30;
    }
    uint8_t t31 = gm_l7;
    uint8_t t32 = (uint8_t)!t31;
    if (t32) {
        gm_b16_8 t33 = gm_l0;
        gm_b16_8 t34 = gm_f_basic_string_ml_n90kq9h_sso7d0d((void *)NULL, cx, NULL, t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t34;
        goto gm_fret;
    }
    uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 8));
    if (t35) {
        gm_l9 = ((uint8_t)1);
    } else {
        uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        uint8_t t37 = (t36 > ((uint32_t)2ULL));
        gm_l9 = t37;
    }
    uint8_t t38 = gm_l9;
    uint8_t t39 = (uint8_t)!t38;
    if (t39) {
        uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 10));
        if (t40) {
            gm_b16_8 t41;
            GM_ST(void *, (uint8_t *)&t41, (void *)(gm_so514oj5nbhcu));
            GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(1));
            gm_l10 = t41;
        } else {
            gm_b16_8 t42;
            GM_ST(void *, (uint8_t *)&t42, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(0));
            gm_l10 = t42;
        }
        gm_b16_8 t43 = gm_l10;
        gm_b16_8 t44 = gm_l0;
        gm_t6j6smj7qoctu t45;
        GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t43);
        GM_ST(gm_b16_8, ((uint8_t *)&t45 + 16), t44);
        gm_b16_8 t46 = gm_f_format_g9g5b0g_sso7d0d((void *)NULL, cx, NULL, &t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
        F.ret = t47;
        goto gm_fret;
    }
    uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 10));
    if (t48) {
        gm_b16_8 t49 = gm_l0;
        gm_b16_8 t50 = gm_f_basic_string_ml_n90kq9h_sso7d0d((void *)NULL, cx, NULL, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t50;
    } else {
        gm_b16_8 t51 = gm_l0;
        gm_b16_8 t52 = gm_f_basic_string_3q58uai_sso7d0d((void *)NULL, cx, NULL, t51, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t52;
    }
    gm_b16_8 t53 = gm_l11;
    F.ret = t53;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
