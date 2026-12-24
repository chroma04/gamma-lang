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
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kkc9chc5kb2_t;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; } gm_t2abnvcnt53ot;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { void * f0; uint64_t f1; } gm_ttf6i6v1da8cm;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t2abnvcnt53ot) == 4 && _Alignof(gm_t2abnvcnt53ot) == 1 && offsetof(gm_t2abnvcnt53ot, f0) == 0 && offsetof(gm_t2abnvcnt53ot, f1) == 1 && offsetof(gm_t2abnvcnt53ot, f2) == 2 && offsetof(gm_t2abnvcnt53ot, f3) == 3, "layout of `(u8, u8, u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_b16_8 f2; gm_t88rcucg1b7uk f3; uint8_t p4[4]; void * f4; } gm_t4tm0650nn5to;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_t5v0c8ia6a5mo;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(u64, u64, u64, u64)`");
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; void * f2; } gm_t6f9getr6gcpr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; gm_b16_8 f3; } gm_tammvh1iespi3;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_ttf6i6v1da8cm f0; uint8_t f1; uint8_t pe[7]; } gm_taordiq61jj46;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; } gm_taqu3436kubri;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; } gm_tekl8c9g34a9k;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tep2drsl9408b;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t f2; uint8_t p3[6]; void * f3; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tf2orqcrphmek;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { uint64_t f0; gm_b16_8 f1; uint32_t f2; uint8_t pe[4]; } gm_tm9oc6v1he136;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; } gm_tplpbqf3duvn3;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttf6i6v1da8cm) == 16 && _Alignof(gm_ttf6i6v1da8cm) == 8 && offsetof(gm_ttf6i6v1da8cm, f0) == 0 && offsetof(gm_ttf6i6v1da8cm, f1) == 8, "layout of `(value: ^const Expr, module: usize)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
typedef struct { uint64_t f0; void * f1; gm_taordiq61jj46 f2; uint32_t f3; gm_t9qkh0rsooc8d f4; uint8_t p5[3]; gm_tiilmfd16v3fc f5; } gm_t0aj6h9h7p3om;
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t4tm0650nn5to) == 56 && _Alignof(gm_t4tm0650nn5to) == 8 && offsetof(gm_t4tm0650nn5to, f0) == 0 && offsetof(gm_t4tm0650nn5to, f1) == 16 && offsetof(gm_t4tm0650nn5to, f2) == 24 && offsetof(gm_t4tm0650nn5to, f3) == 40 && offsetof(gm_t4tm0650nn5to, f4) == 48, "layout of `OpInfo`");
_Static_assert(sizeof(gm_t5v0c8ia6a5mo) == 56 && _Alignof(gm_t5v0c8ia6a5mo) == 8 && offsetof(gm_t5v0c8ia6a5mo, f0) == 0 && offsetof(gm_t5v0c8ia6a5mo, f1) == 16 && offsetof(gm_t5v0c8ia6a5mo, f2) == 20 && offsetof(gm_t5v0c8ia6a5mo, f3) == 32 && offsetof(gm_t5v0c8ia6a5mo, f4) == 40 && offsetof(gm_t5v0c8ia6a5mo, f5) == 48, "layout of `ParamInfo`");
_Static_assert(sizeof(gm_t6f9getr6gcpr) == 24 && _Alignof(gm_t6f9getr6gcpr) == 8 && offsetof(gm_t6f9getr6gcpr, f0) == 0 && offsetof(gm_t6f9getr6gcpr, f1) == 4 && offsetof(gm_t6f9getr6gcpr, f2) == 16, "layout of `Prechecked`");
typedef struct { gm_trqfvmjtt4sij f0; gm_b16_8 f1; } gm_t6igi6646q59o;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { gm_t6f9getr6gcpr f0; uint8_t f1; uint8_t pe[7]; } gm_t6o9qfcuqmagd;
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
typedef struct { void * f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t7bjbmukv26e7;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_t08olq97rscn3 f0; gm_b16_8 f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t99vmhfllumbh;
_Static_assert(sizeof(gm_tammvh1iespi3) == 56 && _Alignof(gm_tammvh1iespi3) == 8 && offsetof(gm_tammvh1iespi3, f0) == 0 && offsetof(gm_tammvh1iespi3, f1) == 16 && offsetof(gm_tammvh1iespi3, f2) == 24 && offsetof(gm_tammvh1iespi3, f3) == 40, "layout of `EffectInfo`");
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_taordiq61jj46) == 24 && _Alignof(gm_taordiq61jj46) == 8 && offsetof(gm_taordiq61jj46, f0) == 0 && offsetof(gm_taordiq61jj46, f1) == 16, "layout of `?(value: ^const Expr, module: usize)`");
_Static_assert(sizeof(gm_taqu3436kubri) == 20 && _Alignof(gm_taqu3436kubri) == 4 && offsetof(gm_taqu3436kubri, f0) == 0 && offsetof(gm_taqu3436kubri, f1) == 4 && offsetof(gm_taqu3436kubri, f2) == 8, "layout of `DeclBreak`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { gm_tibupt4dmcqai f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; gm_t79rbdv4rafe5 f2; uint8_t f3; uint8_t pe[7]; } gm_tcfiotghd1s5k;
typedef struct { gm_b16_8 f0; gm_tiilmfd16v3fc f1; gm_t88rcucg1b7uk f2; uint8_t p3[4]; gm_tnpifv20irnph f3; gm_b16_8 f4; uint8_t f5; uint8_t p6[3]; gm_tl874t2atnlh3 f6; } gm_tcma96a9cuhj7;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; } gm_td7pkamr64l0c;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
typedef struct { gm_tnnjeerolos0a f0; gm_trqfvmjtt4sij f1; } gm_tdtrcq4ju76rh;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
_Static_assert(sizeof(gm_tekl8c9g34a9k) == 32 && _Alignof(gm_tekl8c9g34a9k) == 8 && offsetof(gm_tekl8c9g34a9k, f0) == 0 && offsetof(gm_tekl8c9g34a9k, f1) == 16 && offsetof(gm_tekl8c9g34a9k, f2) == 20, "layout of `DeclWithCheck`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tep2drsl9408b) == 24 && _Alignof(gm_tep2drsl9408b) == 8 && offsetof(gm_tep2drsl9408b, f0) == 0 && offsetof(gm_tep2drsl9408b, f1) == 16, "layout of `(addr: string, t: Ty)`");
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tf2orqcrphmek) == 56 && _Alignof(gm_tf2orqcrphmek) == 8 && offsetof(gm_tf2orqcrphmek, f0) == 0 && offsetof(gm_tf2orqcrphmek, f1) == 16 && offsetof(gm_tf2orqcrphmek, f2) == 17 && offsetof(gm_tf2orqcrphmek, f3) == 24 && offsetof(gm_tf2orqcrphmek, f4) == 32 && offsetof(gm_tf2orqcrphmek, f5) == 40, "layout of `Param`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; } gm_tl7hpf5nlilqq;
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tm9oc6v1he136) == 32 && _Alignof(gm_tm9oc6v1he136) == 8 && offsetof(gm_tm9oc6v1he136, f0) == 0 && offsetof(gm_tm9oc6v1he136, f1) == 8 && offsetof(gm_tm9oc6v1he136, f2) == 24, "layout of `TemplateInstance`");
typedef struct { gm_tiilmfd16v3fc f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; gm_b16_8 f3; uint8_t f4; uint8_t pe[7]; } gm_tme3qhp89m2de;
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
_Static_assert(sizeof(gm_tplpbqf3duvn3) == 8 && _Alignof(gm_tplpbqf3duvn3) == 4 && offsetof(gm_tplpbqf3duvn3, f0) == 0 && offsetof(gm_tplpbqf3duvn3, f1) == 4, "layout of `WithSlot`");
typedef struct { gm_tiilmfd16v3fc f0; uint8_t f1; uint8_t pe[7]; } gm_tqu3m2l3n8mnc;
typedef struct { gm_toceffb697p0u f0; uint8_t f1; uint8_t pe[3]; } gm_trj4m8pa99qp7;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { gm_th2lqbo77pvsc f0; uint32_t f1; uint8_t pe[4]; } gm_tuanp0jbrlb6j;
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
_Static_assert(sizeof(gm_t0aj6h9h7p3om) == 72 && _Alignof(gm_t0aj6h9h7p3om) == 8 && offsetof(gm_t0aj6h9h7p3om, f0) == 0 && offsetof(gm_t0aj6h9h7p3om, f1) == 8 && offsetof(gm_t0aj6h9h7p3om, f2) == 16 && offsetof(gm_t0aj6h9h7p3om, f3) == 40 && offsetof(gm_t0aj6h9h7p3om, f4) == 44 && offsetof(gm_t0aj6h9h7p3om, f5) == 48, "layout of `PendingClause`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t6igi6646q59o) == 56 && _Alignof(gm_t6igi6646q59o) == 8 && offsetof(gm_t6igi6646q59o, f0) == 0 && offsetof(gm_t6igi6646q59o, f1) == 40, "layout of `InferTable`");
_Static_assert(sizeof(gm_t6o9qfcuqmagd) == 32 && _Alignof(gm_t6o9qfcuqmagd) == 8 && offsetof(gm_t6o9qfcuqmagd, f0) == 0 && offsetof(gm_t6o9qfcuqmagd, f1) == 24, "layout of `?Prechecked`");
_Static_assert(sizeof(gm_t7bjbmukv26e7) == 64 && _Alignof(gm_t7bjbmukv26e7) == 8 && offsetof(gm_t7bjbmukv26e7, f0) == 0 && offsetof(gm_t7bjbmukv26e7, f1) == 8 && offsetof(gm_t7bjbmukv26e7, f2) == 24 && offsetof(gm_t7bjbmukv26e7, f3) == 48, "layout of `WhenItems`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t99vmhfllumbh) == 72 && _Alignof(gm_t99vmhfllumbh) == 8 && offsetof(gm_t99vmhfllumbh, f0) == 0 && offsetof(gm_t99vmhfllumbh, f1) == 32 && offsetof(gm_t99vmhfllumbh, f2) == 48 && offsetof(gm_t99vmhfllumbh, f3) == 56, "layout of `Clause`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tcfiotghd1s5k) == 88 && _Alignof(gm_tcfiotghd1s5k) == 8 && offsetof(gm_tcfiotghd1s5k, f0) == 0 && offsetof(gm_tcfiotghd1s5k, f1) == 24 && offsetof(gm_tcfiotghd1s5k, f2) == 40 && offsetof(gm_tcfiotghd1s5k, f3) == 80, "layout of `TestDecl`");
_Static_assert(sizeof(gm_tcma96a9cuhj7) == 96 && _Alignof(gm_tcma96a9cuhj7) == 8 && offsetof(gm_tcma96a9cuhj7, f0) == 0 && offsetof(gm_tcma96a9cuhj7, f1) == 16 && offsetof(gm_tcma96a9cuhj7, f2) == 40 && offsetof(gm_tcma96a9cuhj7, f3) == 48 && offsetof(gm_tcma96a9cuhj7, f4) == 64 && offsetof(gm_tcma96a9cuhj7, f5) == 80 && offsetof(gm_tcma96a9cuhj7, f6) == 84, "layout of `HandlerTemplate`");
_Static_assert(sizeof(gm_td7pkamr64l0c) == 80 && _Alignof(gm_td7pkamr64l0c) == 8 && offsetof(gm_td7pkamr64l0c, f0) == 0 && offsetof(gm_td7pkamr64l0c, f1) == 40, "layout of `ScopeState`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdtrcq4ju76rh) == 48 && _Alignof(gm_tdtrcq4ju76rh) == 8 && offsetof(gm_tdtrcq4ju76rh, f0) == 0 && offsetof(gm_tdtrcq4ju76rh, f1) == 8, "layout of `ParamData`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
typedef struct { uint64_t f0; gm_t0aj6h9h7p3om f1; } gm_tjlipo8tm3385;
typedef struct { gm_tuanp0jbrlb6j f0; uint8_t f1; uint8_t pe[7]; } gm_tjvtgq0p0sehv;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tv2uf4leil5hq v0; gm_t7bjbmukv26e7 v1; void * v2; gm_tcfiotghd1s5k v3; void * v4; } f1; } gm_tkoope2qgegd9;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; uint64_t f2; gm_b16_8 f3; gm_t88rcucg1b7uk f4; uint8_t p5[4]; gm_tnpifv20irnph f5; gm_b16_8 f6; gm_tqu3m2l3n8mnc f7; uint8_t f8; uint8_t p9[3]; gm_t9805qtonbsag f9; uint8_t p10[4]; uint64_t f10; gm_b16_8 f11; gm_b16_8 f12; gm_b16_8 f13; } gm_tl3kk5hlfr2df;
_Static_assert(sizeof(gm_tl7hpf5nlilqq) == 56 && _Alignof(gm_tl7hpf5nlilqq) == 8 && offsetof(gm_tl7hpf5nlilqq, f0) == 0 && offsetof(gm_tl7hpf5nlilqq, f1) == 16, "layout of `Fix`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
typedef struct { uint64_t f0; gm_tme3qhp89m2de f1; } gm_tm46du7fjnkr8;
_Static_assert(sizeof(gm_tme3qhp89m2de) == 72 && _Alignof(gm_tme3qhp89m2de) == 8 && offsetof(gm_tme3qhp89m2de, f0) == 0 && offsetof(gm_tme3qhp89m2de, f1) == 24 && offsetof(gm_tme3qhp89m2de, f2) == 32 && offsetof(gm_tme3qhp89m2de, f3) == 48 && offsetof(gm_tme3qhp89m2de, f4) == 64, "layout of `HandlerDeclInfo`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; gm_t428ue2u3hf5g v1; } f1; } gm_toa2vhe3l4hfr;
_Static_assert(sizeof(gm_tqu3m2l3n8mnc) == 32 && _Alignof(gm_tqu3m2l3n8mnc) == 8 && offsetof(gm_tqu3m2l3n8mnc, f0) == 0 && offsetof(gm_tqu3m2l3n8mnc, f1) == 24, "layout of `?FnInstance`");
_Static_assert(sizeof(gm_trj4m8pa99qp7) == 20 && _Alignof(gm_trj4m8pa99qp7) == 4 && offsetof(gm_trj4m8pa99qp7, f0) == 0 && offsetof(gm_trj4m8pa99qp7, f1) == 16, "layout of `?NeedsAt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_tuanp0jbrlb6j) == 32 && _Alignof(gm_tuanp0jbrlb6j) == 8 && offsetof(gm_tuanp0jbrlb6j, f0) == 0 && offsetof(gm_tuanp0jbrlb6j, f1) == 24, "layout of `ForLabel`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { uint64_t f0; gm_toa2vhe3l4hfr f1; } gm_tdr8bh2bm3fc8;
_Static_assert(sizeof(gm_tjlipo8tm3385) == 80 && _Alignof(gm_tjlipo8tm3385) == 8 && offsetof(gm_tjlipo8tm3385, f0) == 0 && offsetof(gm_tjlipo8tm3385, f1) == 8, "layout of `(usize, PendingClause)`");
_Static_assert(sizeof(gm_tjvtgq0p0sehv) == 40 && _Alignof(gm_tjvtgq0p0sehv) == 8 && offsetof(gm_tjvtgq0p0sehv, f0) == 0 && offsetof(gm_tjvtgq0p0sehv, f1) == 32, "layout of `?ForLabel`");
_Static_assert(sizeof(gm_tkoope2qgegd9) == 96 && _Alignof(gm_tkoope2qgegd9) == 8 && offsetof(gm_tkoope2qgegd9, f0) == 0 && offsetof(gm_tkoope2qgegd9, f1) == 8, "layout of `ItemKind`");
_Static_assert(sizeof(gm_tl3kk5hlfr2df) == 200 && _Alignof(gm_tl3kk5hlfr2df) == 8 && offsetof(gm_tl3kk5hlfr2df, f0) == 0 && offsetof(gm_tl3kk5hlfr2df, f1) == 16 && offsetof(gm_tl3kk5hlfr2df, f2) == 32 && offsetof(gm_tl3kk5hlfr2df, f3) == 40 && offsetof(gm_tl3kk5hlfr2df, f4) == 56 && offsetof(gm_tl3kk5hlfr2df, f5) == 64 && offsetof(gm_tl3kk5hlfr2df, f6) == 80 && offsetof(gm_tl3kk5hlfr2df, f7) == 96 && offsetof(gm_tl3kk5hlfr2df, f8) == 128 && offsetof(gm_tl3kk5hlfr2df, f9) == 132 && offsetof(gm_tl3kk5hlfr2df, f10) == 144 && offsetof(gm_tl3kk5hlfr2df, f11) == 152 && offsetof(gm_tl3kk5hlfr2df, f12) == 168 && offsetof(gm_tl3kk5hlfr2df, f13) == 184, "layout of `FnSig`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tm46du7fjnkr8) == 80 && _Alignof(gm_tm46du7fjnkr8) == 8 && offsetof(gm_tm46du7fjnkr8, f0) == 0 && offsetof(gm_tm46du7fjnkr8, f1) == 8, "layout of `(usize, HandlerDeclInfo)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t9805qtonbsag f1; gm_t9805qtonbsag f2; gm_tkn42u7na3t81 f3; uint8_t p4[4]; gm_tjvtgq0p0sehv f4; gm_tkn42u7na3t81 f5; gm_tqu3m2l3n8mnc f6; } gm_tnqmlaad6uchl;
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_toa2vhe3l4hfr) == 40 && _Alignof(gm_toa2vhe3l4hfr) == 8 && offsetof(gm_toa2vhe3l4hfr, f0) == 0 && offsetof(gm_toa2vhe3l4hfr, f1) == 8, "layout of `GenericArg`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; gm_th2lqbo77pvsc f2; gm_b16_8 f3; gm_t9qkh0rsooc8d f4; uint8_t p5[7]; gm_tkoope2qgegd9 f5; } gm_tvpnktv5fo8nl;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
typedef struct { gm_tnqmlaad6uchl f0; uint8_t f1; uint8_t pe[7]; } gm_t403eokj7ifg9;
_Static_assert(sizeof(gm_tdr8bh2bm3fc8) == 48 && _Alignof(gm_tdr8bh2bm3fc8) == 8 && offsetof(gm_tdr8bh2bm3fc8, f0) == 0 && offsetof(gm_tdr8bh2bm3fc8, f1) == 8, "layout of `(usize, GenericArg)`");
_Static_assert(sizeof(gm_tnqmlaad6uchl) == 112 && _Alignof(gm_tnqmlaad6uchl) == 8 && offsetof(gm_tnqmlaad6uchl, f0) == 0 && offsetof(gm_tnqmlaad6uchl, f1) == 4 && offsetof(gm_tnqmlaad6uchl, f2) == 12 && offsetof(gm_tnqmlaad6uchl, f3) == 20 && offsetof(gm_tnqmlaad6uchl, f4) == 32 && offsetof(gm_tnqmlaad6uchl, f5) == 72 && offsetof(gm_tnqmlaad6uchl, f6) == 80, "layout of `ClauseInfo`");
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
typedef struct { uint64_t f0; gm_tvpnktv5fo8nl f1; } gm_tp8h583g7s5hd;
_Static_assert(sizeof(gm_tvpnktv5fo8nl) == 160 && _Alignof(gm_tvpnktv5fo8nl) == 8 && offsetof(gm_tvpnktv5fo8nl, f0) == 0 && offsetof(gm_tvpnktv5fo8nl, f1) == 4 && offsetof(gm_tvpnktv5fo8nl, f2) == 16 && offsetof(gm_tvpnktv5fo8nl, f3) == 40 && offsetof(gm_tvpnktv5fo8nl, f4) == 56 && offsetof(gm_tvpnktv5fo8nl, f5) == 64, "layout of `Item`");
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_t403eokj7ifg9) == 120 && _Alignof(gm_t403eokj7ifg9) == 8 && offsetof(gm_t403eokj7ifg9, f0) == 0 && offsetof(gm_t403eokj7ifg9, f1) == 112, "layout of `?ClauseInfo`");
typedef struct { gm_trqfvmjtt4sij f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; uint32_t f5; uint8_t f6; uint8_t p7[3]; uint64_t f7; gm_t9805qtonbsag f8; uint8_t f9; uint8_t f10; uint8_t p11[2]; gm_tkn42u7na3t81 f11; uint8_t p12[4]; gm_t403eokj7ifg9 f12; gm_trqfvmjtt4sij f13; gm_trqfvmjtt4sij f14; } gm_tjhr0bdm69ios;
_Static_assert(sizeof(gm_tp8h583g7s5hd) == 168 && _Alignof(gm_tp8h583g7s5hd) == 8 && offsetof(gm_tp8h583g7s5hd, f0) == 0 && offsetof(gm_tp8h583g7s5hd, f1) == 8, "layout of `OtherItem`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
typedef struct { gm_tjhr0bdm69ios f0; void * f1; uint64_t f2; gm_trqfvmjtt4sij f3; gm_t6igi6646q59o f4; gm_trqfvmjtt4sij f5; gm_trqfvmjtt4sij f6; gm_trqfvmjtt4sij f7; gm_trqfvmjtt4sij f8; gm_trj4m8pa99qp7 f9; uint8_t p10[4]; gm_trqfvmjtt4sij f10; uint8_t f11; uint8_t p12[7]; gm_t6o9qfcuqmagd f12; gm_trqfvmjtt4sij f13; gm_trqfvmjtt4sij f14; gm_trqfvmjtt4sij f15; gm_trqfvmjtt4sij f16; gm_trqfvmjtt4sij f17; gm_trqfvmjtt4sij f18; gm_trqfvmjtt4sij f19; gm_trqfvmjtt4sij f20; gm_trqfvmjtt4sij f21; gm_trqfvmjtt4sij f22; gm_trqfvmjtt4sij f23; gm_trqfvmjtt4sij f24; gm_trqfvmjtt4sij f25; gm_trqfvmjtt4sij f26; uint8_t f27; uint8_t p28[7]; gm_trqfvmjtt4sij f28; void * f29; } gm_t3jjh873ae1da;
_Static_assert(sizeof(gm_tjhr0bdm69ios) == 384 && _Alignof(gm_tjhr0bdm69ios) == 8 && offsetof(gm_tjhr0bdm69ios, f0) == 0 && offsetof(gm_tjhr0bdm69ios, f1) == 40 && offsetof(gm_tjhr0bdm69ios, f2) == 48 && offsetof(gm_tjhr0bdm69ios, f3) == 64 && offsetof(gm_tjhr0bdm69ios, f4) == 104 && offsetof(gm_tjhr0bdm69ios, f5) == 144 && offsetof(gm_tjhr0bdm69ios, f6) == 148 && offsetof(gm_tjhr0bdm69ios, f7) == 152 && offsetof(gm_tjhr0bdm69ios, f8) == 160 && offsetof(gm_tjhr0bdm69ios, f9) == 168 && offsetof(gm_tjhr0bdm69ios, f10) == 169 && offsetof(gm_tjhr0bdm69ios, f11) == 172 && offsetof(gm_tjhr0bdm69ios, f12) == 184 && offsetof(gm_tjhr0bdm69ios, f13) == 304 && offsetof(gm_tjhr0bdm69ios, f14) == 344, "layout of `Frame`");
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_t3jjh873ae1da) == 1376 && _Alignof(gm_t3jjh873ae1da) == 8 && offsetof(gm_t3jjh873ae1da, f0) == 0 && offsetof(gm_t3jjh873ae1da, f1) == 384 && offsetof(gm_t3jjh873ae1da, f2) == 392 && offsetof(gm_t3jjh873ae1da, f3) == 400 && offsetof(gm_t3jjh873ae1da, f4) == 440 && offsetof(gm_t3jjh873ae1da, f5) == 496 && offsetof(gm_t3jjh873ae1da, f6) == 536 && offsetof(gm_t3jjh873ae1da, f7) == 576 && offsetof(gm_t3jjh873ae1da, f8) == 616 && offsetof(gm_t3jjh873ae1da, f9) == 656 && offsetof(gm_t3jjh873ae1da, f10) == 680 && offsetof(gm_t3jjh873ae1da, f11) == 720 && offsetof(gm_t3jjh873ae1da, f12) == 728 && offsetof(gm_t3jjh873ae1da, f13) == 760 && offsetof(gm_t3jjh873ae1da, f14) == 800 && offsetof(gm_t3jjh873ae1da, f15) == 840 && offsetof(gm_t3jjh873ae1da, f16) == 880 && offsetof(gm_t3jjh873ae1da, f17) == 920 && offsetof(gm_t3jjh873ae1da, f18) == 960 && offsetof(gm_t3jjh873ae1da, f19) == 1000 && offsetof(gm_t3jjh873ae1da, f20) == 1040 && offsetof(gm_t3jjh873ae1da, f21) == 1080 && offsetof(gm_t3jjh873ae1da, f22) == 1120 && offsetof(gm_t3jjh873ae1da, f23) == 1160 && offsetof(gm_t3jjh873ae1da, f24) == 1200 && offsetof(gm_t3jjh873ae1da, f25) == 1240 && offsetof(gm_t3jjh873ae1da, f26) == 1280 && offsetof(gm_t3jjh873ae1da, f27) == 1320 && offsetof(gm_t3jjh873ae1da, f28) == 1328 && offsetof(gm_t3jjh873ae1da, f29) == 1368, "layout of `FnCx`");
struct gm_fr_add_fix_edits_em0b48a {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* l */
    gm_b0_1 ret;
};
struct gm_fr_add_label_50fj7vv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_arg_may_unify_qmi580g {
    gm_frame h;
    gm_toa2vhe3l4hfr l1; /* a */
    gm_toa2vhe3l4hfr l2; /* b */
    uint8_t ret;
};
struct gm_fr_array_kind_same_rl3epej {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_check_clause_1b0dqf0 {
    gm_frame h;
    gm_t0aj6h9h7p3om l1; /* p */
    gm_tl3kk5hlfr2df l2; /* sig */
    gm_td7pkamr64l0c l3; /* outer */
    gm_trqfvmjtt4sij l5; /* runtime */
    gm_t5v0c8ia6a5mo l8; /* q */
    gm_t3jjh873ae1da l9; /* cx */
    gm_b0_1 ret;
};
struct gm_fr_check_decl_breaks_pk9cnmn {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* reported */
    gm_t4gut2c9fj1kt l14; /* e */
    gm_b0_1 ret;
};
struct gm_fr_check_handler_clauses_n3lq2s1 {
    gm_frame h;
    gm_t0aj6h9h7p3om l4; /* p */
    gm_b0_1 ret;
};
struct gm_fr_check_pending_clause_33df87a {
    gm_frame h;
    gm_t0aj6h9h7p3om l5; /* p */
    uint8_t ret;
};
struct gm_fr_clause_may_break_iuou7ii {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_decl_clause_0i5kmeb {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_declare_handler_gd3gpcg {
    gm_frame h;
    void * l0; /* s */
    gm_trqfvmjtt4sij l3; /* params */
    gm_tf2orqcrphmek l7; /* p */
    gm_trqfvmjtt4sij l21; /* generics */
    gm_t5v0c8ia6a5mo l24; /* p */
    gm_trqfvmjtt4sij l26; /* seen */
    gm_t5v0c8ia6a5mo l29; /* p */
    gm_tammvh1iespi3 l31; /* info */
    gm_tme3qhp89m2de l35; /* d */
    gm_tcma96a9cuhj7 l39; /* probe */
    gm_tme3qhp89m2de l42; /* d */
    gm_tcma96a9cuhj7 l45; /* t */
    gm_toa2vhe3l4hfr l50; /* x */
    gm_t99vmhfllumbh l53; /* c */
    gm_t4tm0650nn5to l57; /* o */
    gm_trqfvmjtt4sij l58; /* clauses */
    gm_t4tm0650nn5to l62; /* o */
    gm_trqfvmjtt4sij l66; /* cparams */
    gm_b0_1 ret;
};
struct gm_fr_declare_handlers_c3ac89r {
    gm_frame h;
    gm_tp8h583g7s5hd l4; /* o */
    gm_b0_1 ret;
};
struct gm_fr_default_clause_value_9dh5kam {
    gm_frame h;
    void * ret;
};
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_effects_r0iv3pv {
    gm_frame h;
    gm_tnpifv20irnph ret;
};
struct gm_fr_empty_slice_2k4643t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_3jt8vgk_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_7od16il {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8fnsr5h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_92arfe8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dgpnm3t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_f6g91fe {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_he774nl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_hii1vte {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jbu9fo3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qmcc4fe {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r81t436 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s6l2ctu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s801pu6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_tslvjbf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_enter_module_scope_011vo5a {
    gm_frame h;
    gm_td7pkamr64l0c l1; /* saved */
    gm_td7pkamr64l0c ret;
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
struct gm_fr_extend_1eek7pr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_vi643oe {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
};
struct gm_fr_fn_9a1fl4j {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_ghsfpgh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_2jvuiro {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_74vh99o {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8h6eueo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_cuciug8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_klj2nqm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lcdfep5 {
    gm_frame h;
    gm_tud7oovfvnf43 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_lveqqdp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mgpfvh0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tv3i6qj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vjlriis {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fresh_param_442g4m9 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_handler_template_args_dlm07kb {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* binds */
    gm_trqfvmjtt4sij l4; /* args */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_handlers_of_type_5gareb4 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_tme3qhp89m2de l6; /* d */
    gm_tcma96a9cuhj7 l10; /* tpl */
    gm_trqfvmjtt4sij l27; /* clauses */
    gm_b16_8 ret;
};
struct gm_fr_ident_is_uo88ron {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_effects_kind_uutbf9u {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_word_byte_q4au58k {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_leave_module_scope_4hp5mc4 {
    gm_frame h;
    gm_td7pkamr64l0c l1; /* saved */
    gm_b0_1 ret;
};
struct gm_fr_list_0bj26n7 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_1jabh22 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_4kh12ib {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_5kg5cjm_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7s4om10 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_af74s0q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_jekodor {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_oalq03d {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_may_unify_0noeh56 {
    gm_frame h;
    gm_tlehlk3mrhb8h l3; /* ka */
    gm_tlehlk3mrhb8h l4; /* kb */
    gm_toa2vhe3l4hfr l54; /* p */
    uint8_t ret;
};
struct gm_fr_missing_decl_clause_9p74ovr {
    gm_frame h;
    gm_t4gut2c9fj1kt l5; /* d */
    gm_trqfvmjtt4sij l10; /* names */
    gm_t5v0c8ia6a5mo l13; /* p */
    gm_trqfvmjtt4sij l19; /* edits */
    gm_b0_1 ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_new_param_7010dt4 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_0mk7udh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_0o3323p {
    gm_frame h;
    gm_tl7hpf5nlilqq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_9gv7k4m {
    gm_frame h;
    gm_tcma96a9cuhj7 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_b9c0fdf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_bth3krn {
    gm_frame h;
    gm_tdtrcq4ju76rh l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_h69n5fi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k96mobn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_kiclmcn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_mi6l2kj {
    gm_frame h;
    gm_tme3qhp89m2de l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_o8u01sh {
    gm_frame h;
    gm_t5v0c8ia6a5mo l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_qkkb0em {
    gm_frame h;
    gm_t0aj6h9h7p3om l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_1sqb3ir {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_58vn30g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5mao3rk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_7sj41hq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8d45hjk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8skjmj4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_a304ri6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_lq604tk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ub69oip {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_urfcki5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_v0p8ic9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_restore_scope_edqq1v8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_show_8uijkbs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_template_9o92cvv {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_template_instance_is_ovv1pcj {
    gm_frame h;
    gm_tcma96a9cuhj7 l4; /* tpl */
    uint8_t ret;
};
struct gm_fr_template_map_lfm02i0 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* map */
    gm_b16_8 ret;
};
struct gm_fr_template_probe_is_d1ep4c6 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_truncate_7r782uc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_daelje0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_dsb08pk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_upeumbt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_type_ty_9ph2gbr {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unscope_type_params_bofhhep {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_walk_v858co7 {
    gm_frame h;
    void * l0; /* s */
    gm_closure l2; /* f */
    gm_tlehlk3mrhb8h l3; /* k */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_arg_may_unify_qmi580g(void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_arg_may_unify_qmi580g_c(void * a0, gm_toa2vhe3l4hfr a1, gm_toa2vhe3l4hfr a2);
__attribute__((aligned(4))) uint8_t gm_f_array_kind_same_rl3epej(gm_tnnjeerolos0a a0, gm_tnnjeerolos0a a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bound_to_5c11t0h(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_clause_1b0dqf0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_clause_1b0dqf0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_decl_breaks_pk9cnmn(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_decl_breaks_pk9cnmn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_handler_clauses_n3lq2s1(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_handler_clauses_n3lq2s1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_check_pending_clause_33df87a(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_check_pending_clause_33df87a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void * gm_f_clause_body_93ierdg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_clause_body_93ierdg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) uint8_t gm_f_clause_may_break_iuou7ii(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_clause_signature_9v4rkv8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_clause_signature_9v4rkv8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_clause_value_tpeb80m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_clause_value_tpeb80m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) int32_t gm_f_cmp_key_c6mirrv(void * a0, void * a1);
__attribute__((aligned(4))) int32_t gm_f_cmp_ref_8ntrqll(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_decl_clause_0i5kmeb(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_declare_clause_params_7bqbscg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_declare_clause_params_7bqbscg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_handler_gd3gpcg(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_handler_gd3gpcg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_handlers_c3ac89r(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_handlers_c3ac89r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_declare_temps_a7fc14v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void * gm_f_declare_temps_a7fc14v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_default_clause_params_s132h0h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_default_clause_params_s132h0h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_default_clause_value_9dh5kam(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) void * gm_f_default_clause_value_9dh5kam_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_default_value_lo723gi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_default_value_lo723gi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2k4643t(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3jt8vgk_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7od16il(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8fnsr5h(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dgpnm3t(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_f6g91fe(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_he774nl(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hii1vte(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jbu9fo3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qmcc4fe(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s6l2ctu(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s801pu6(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tslvjbf(void);
inline __attribute__((aligned(4))) void gm_f_enter_module_scope_011vo5a(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_enter_module_scope_011vo5a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vi643oe(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vi643oe_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_finish_m8t0599(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_finish_m8t0599_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_9a1fl4j(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) void gm_f_fn_cx_hgvq15e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2, gm_tnpifv20irnph a3);
__attribute__((aligned(4))) void gm_f_fn_cx_hgvq15e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2, gm_tnpifv20irnph a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ghsfpgh(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) void gm_f_for_each_component_o5cuh7c(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2jvuiro(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2jvuiro_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_74vh99o(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_74vh99o_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8h6eueo(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8h6eueo_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cuciug8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cuciug8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fq216g1(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fq216g1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_klj2nqm(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_klj2nqm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lcdfep5(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lcdfep5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lveqqdp(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lveqqdp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mgpfvh0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mgpfvh0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tv3i6qj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tv3i6qj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vjlriis(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vjlriis_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_param_442g4m9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_param_442g4m9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_handler_template_args_dlm07kb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_handler_template_args_dlm07kb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_handlers_of_type_5gareb4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_handlers_of_type_5gareb4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint8_t gm_f_ident_is_uo88ron(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint32_t gm_f_instantiate_35r5pb2(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) uint32_t gm_f_instantiate_35r5pb2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_effects_kind_uutbf9u(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_word_byte_q4au58k(uint8_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_leave_module_scope_4hp5mc4(void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_list_0bj26n7(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0bj26n7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_1jabh22(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_1jabh22_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_4kh12ib(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_4kh12ib_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5kg5cjm_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5kg5cjm_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7s4om10_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_af74s0q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_af74s0q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jekodor(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jekodor_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_oalq03d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_oalq03d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_match_params_6vndkud(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_match_params_6vndkud_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, void * a3);
__attribute__((aligned(4))) uint8_t gm_f_may_unify_0noeh56(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_missing_decl_clause_9p74ovr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, void * a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_missing_decl_clause_9p74ovr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, void * a4);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint32_t gm_f_new_nested_fn_r5u4ioo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint64_t a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, gm_tnpifv20irnph a7);
__attribute__((aligned(4))) uint32_t gm_f_new_nested_fn_r5u4ioo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint64_t a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, gm_tnpifv20irnph a7);
inline __attribute__((aligned(4))) uint32_t gm_f_new_param_7010dt4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tnnjeerolos0a a2);
inline __attribute__((aligned(4))) uint32_t gm_f_new_param_7010dt4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tnnjeerolos0a a2);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9gv7k4m(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9gv7k4m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_b9c0fdf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_b9c0fdf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bth3krn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bth3krn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mi6l2kj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mi6l2kj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_qkkb0em(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_qkkb0em_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5mao3rk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5mao3rk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8d45hjk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8d45hjk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a304ri6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a304ri6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_lq604tk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_lq604tk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ub69oip(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ub69oip_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_remove_76216q8(void *gm_out, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_resolve_effect_list_uhjlh6o(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_resolve_effect_list_uhjlh6o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_resolve_effect_ref_bggirs2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_resolve_effect_ref_bggirs2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_type_jjodbei(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_type_jjodbei_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_scope_type_params_2di4dm5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_scope_type_params_2di4dm5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_h9ikvs5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_h9ikvs5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_subst_a2s1mb3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_subst_a2s1mb3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_subst_effects_jnlbu5m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_subst_effects_jnlbu5m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_subst_eref_kf9o1q5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_subst_eref_kf9o1q5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint32_t gm_f_template_9o92cvv(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_template_instance_is_ovv1pcj(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) uint8_t gm_f_template_instance_is_ovv1pcj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_template_map_lfm02i0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_template_map_lfm02i0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_template_probe_is_d1ep4c6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) uint8_t gm_f_template_probe_is_d1ep4c6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_type_ty_9ph2gbr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_type_ty_9ph2gbr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_unscope_type_params_bofhhep(void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_walk_v858co7(void * a0, gm_csguankko4lmhd a1, gm_closure a2);
extern const gm_kkc9chc5kb2_t gm_kkc9chc5kb2[1] __attribute__((aligned(8)));
extern const uint8_t gm_s2737i1iq57nf[5];
extern const uint8_t gm_s7356otkneuq6[101];
extern const uint8_t gm_s8075t766i1f0[50];
extern const uint8_t gm_s8av3ru5o85v4[6];
extern const uint8_t gm_s8cu87lmd6ng8[17];
extern const uint8_t gm_s9ap8gk0oj12e[73];
extern const uint8_t gm_sa1fi6rhoit0d[20];
extern const uint8_t gm_sagtv6bs2sviu[111];
extern const uint8_t gm_sal83f6sn6m3n[78];
extern const uint8_t gm_sc8o4oaph9gbr[2];
extern const uint8_t gm_sg0bl57kiha8j[27];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sgbumttiou4de[8];
extern const uint8_t gm_sgjkgsqdq34nu[37];
extern const uint8_t gm_shgs4mhfo83d2[9];
extern const uint8_t gm_sho5nuaja1vvf[5];
extern const uint8_t gm_shqja2jbdo2o0[58];
extern const uint8_t gm_sm8t3g6c72ol4[62];
extern const uint8_t gm_so6vnjso26a5e[9];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcgr2mvgis129a[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcv1nri2247d2r[];
extern const gm_tmpl gm_tpl5m2t8us2v800;
extern const gm_tmpl gm_tpl73dfrd33duqe;
extern const gm_tmpl gm_tpl84h7350ko1q9;
extern const gm_tmpl gm_tpl9ag92r71r0vm;
extern const gm_tmpl gm_tpldtaonf5laaam;
extern const gm_tmpl gm_tplfc08pcq9dhq6;
extern const gm_tmpl gm_tplg7bh9jeid72i;
extern const gm_tmpl gm_tplggnuionimjk9;
extern const gm_tmpl gm_tplsgoark2bt8qs;
extern const gm_tmpl gm_tplsk8in0nloalf;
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
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_add_fix_edits_em0b48a F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* message */
    gm_b16_8 gm_l2; /* edits */
    GM_STACK_CHECK(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_jekodor((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t4 = gm_l2;
    gm_b0_1 t5 = gm_f_extend_1eek7pr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 120);
        gm_b16_8 t8 = gm_l1;
        gm_trqfvmjtt4sij t9 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_tl7hpf5nlilqq t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 16), t9);
        gm_b0_1 t11 = gm_f_push_0o3323p((void *)NULL, cx, NULL, t7, &t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_add_fix_edits_em0b48a F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* message */
    gm_b16_8 gm_l2; /* edits */
    GM_STACK_CHECK(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_jekodor_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t4 = gm_l2;
    gm_b0_1 t5 = gm_f_extend_1eek7pr_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 120);
        gm_b16_8 t8 = gm_l1;
        gm_trqfvmjtt4sij t9 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_tl7hpf5nlilqq t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 16), t9);
        gm_b0_1 t11 = gm_f_push_0o3323p_sso7d0d((void *)NULL, cx, NULL, t7, &t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_add_label_50fj7vv F;
    void * gm_l0; /* d */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 40);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_tbgd14esf0jvi t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b0_1 t7 = gm_f_push_kiclmcn((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_add_label_50fj7vv F;
    void * gm_l0; /* d */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 40);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_tbgd14esf0jvi t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b0_1 t7 = gm_f_push_kiclmcn_sso7d0d((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) void * gm_f_default_clause_value_9dh5kam(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_default_clause_value_9dh5kam F;
    void * gm_l0; /* cx */
    void * gm_l1; /* d */
    uint64_t gm_l2; /* module */
    gm_t88rcucg1b7uk gm_l3; /* ret */
    void * gm_l4; /* body */
    GM_STACK_CHECK(&F, 141u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l2;
    void * t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l3;
    void * t6 = gm_f_default_value_lo723gi((void *)NULL, cx, NULL, t2, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t6;
    void * t7 = gm_l0;
    void * t8 = gm_l4;
    gm_t88rcucg1b7uk t9 = gm_l3;
    gm_t9qkh0rsooc8d t10;
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)0ULL));
    void * t11 = gm_f_clause_body_93ierdg((void *)NULL, cx, NULL, t7, t8, t10, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t11;
    void * t12 = gm_l0;
    void * t13 = gm_l4;
    void * t14 = gm_f_declare_temps_a7fc14v((void *)NULL, cx, NULL, t12, ((uint64_t)0ULL), t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void * gm_f_default_clause_value_9dh5kam_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_default_clause_value_9dh5kam F;
    void * gm_l0; /* cx */
    void * gm_l1; /* d */
    uint64_t gm_l2; /* module */
    gm_t88rcucg1b7uk gm_l3; /* ret */
    void * gm_l4; /* body */
    GM_STACK_CHECK(&F, 141u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l2;
    void * t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l3;
    void * t6 = gm_f_default_value_lo723gi_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t6;
    void * t7 = gm_l0;
    void * t8 = gm_l4;
    gm_t88rcucg1b7uk t9 = gm_l3;
    gm_t9qkh0rsooc8d t10;
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)0ULL));
    void * t11 = gm_f_clause_body_93ierdg_sso7d0d((void *)NULL, cx, NULL, t7, t8, t10, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t11;
    void * t12 = gm_l0;
    void * t13 = gm_l4;
    void * t14 = gm_f_declare_temps_a7fc14v_sso7d0d((void *)NULL, cx, NULL, t12, ((uint64_t)0ULL), t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_emit_dph5v1e F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_b0_1 t5 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t4, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_emit_dph5v1e F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_b0_1 t5 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t4, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_effects_r0iv3pv F;
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&t2));
    gm_tnpifv20irnph t4;
    GM_ST(gm_b16_8, ((uint8_t *)&t4 + 0), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2k4643t(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_2k4643t F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3jt8vgk_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3jt8vgk_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7od16il(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_7od16il F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8fnsr5h(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8fnsr5h F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_92arfe8 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_d914i5u F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dgpnm3t(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dgpnm3t F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_f6g91fe(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_f6g91fe F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 128)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_he774nl(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_he774nl F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hii1vte(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_hii1vte F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jbu9fo3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jbu9fo3 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qmcc4fe(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qmcc4fe F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_r81t436 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s6l2ctu(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s6l2ctu F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s801pu6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s801pu6 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tslvjbf(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_tslvjbf F;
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
inline __attribute__((aligned(4))) void gm_f_enter_module_scope_011vo5a(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_enter_module_scope_011vo5a F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 200u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        gm_trqfvmjtt4sij t4 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t2) + 1824));
        gm_trqfvmjtt4sij t5 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t3) + 1864));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1 + 0), t4);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1 + 40), t5);
    }
    {
        void * t6 = gm_l0;
        gm_trqfvmjtt4sij t7;
        gm_f_list_1jabh22((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t6) + 1824), t7);
    }
    {
        void * t8 = gm_l0;
        gm_trqfvmjtt4sij t9;
        gm_f_list_0bj26n7((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t8) + 1864), t9);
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
inline __attribute__((aligned(4))) void gm_f_enter_module_scope_011vo5a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_enter_module_scope_011vo5a F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 200u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        gm_trqfvmjtt4sij t4 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t2) + 1824));
        gm_trqfvmjtt4sij t5 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t3) + 1864));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1 + 0), t4);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1 + 40), t5);
    }
    {
        void * t6 = gm_l0;
        gm_trqfvmjtt4sij t7;
        gm_f_list_1jabh22_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t6) + 1824), t7);
    }
    {
        void * t8 = gm_l0;
        gm_trqfvmjtt4sij t9;
        gm_f_list_0bj26n7_sso7d0d((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t8) + 1864), t9);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_1eek7pr F;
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
        gm_b0_1 t16 = gm_f_regrow_urfcki5((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 32);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_1eek7pr F;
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
        gm_b0_1 t16 = gm_f_regrow_urfcki5_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 32);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vi643oe(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_vi643oe F;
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
        gm_b0_1 t16 = gm_f_regrow_7sj41hq((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 56)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 56);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vi643oe_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_vi643oe F;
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
        gm_b0_1 t16 = gm_f_regrow_7sj41hq_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 56)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 56);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_file_o15fqku F;
    void * gm_l0; /* sm */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcv1nri2247d2r, 115, 75);
    void * t6 = (void *)(((uint8_t *)t3) + (uintptr_t)t5 * 80);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_9a1fl4j(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_9a1fl4j F;
    gm_t88rcucg1b7uk gm_l0; /* c */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_walk_v858co7 *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t3 = gm_l0;
    gm_closure t4 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_walk_v858co7 *)((&F.h)->up))->l2));
    gm_f_walk_v858co7(t2, GM_CONV(gm_csguankko4lmhd, t3), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ghsfpgh(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_ghsfpgh F;
    gm_t88rcucg1b7uk gm_l0; /* t */
    uint32_t gm_l1; /* p */
    GM_STACK_CHECK(&F, 102u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tlehlk3mrhb8h gm_l2;
    {
        {
            void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_declare_handler_gd3gpcg *)((&F.h)->up))->l0));
            void * t5 = (void *)(((uint8_t *)t4) + 8);
            gm_t88rcucg1b7uk t6 = gm_l0;
            gm_f_kind_jcnt4hm((void *)&gm_l2, t5, GM_CONV(gm_csguankko4lmhd, t6));
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)19ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_l1 = t9;
            void * t10 = (void *)((uint8_t *)&((struct gm_fr_declare_handler_gd3gpcg *)((&F.h)->up))->l26);
            uint32_t t11 = gm_l1;
            gm_b0_1 t12 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2jvuiro(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_2jvuiro F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so6vnjso26a5e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsgoark2bt8qs), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2jvuiro_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_2jvuiro F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so6vnjso26a5e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsgoark2bt8qs), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_74vh99o(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_74vh99o F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg0bl57kiha8j));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5m2t8us2v800), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_74vh99o_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_74vh99o F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg0bl57kiha8j));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5m2t8us2v800), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8h6eueo(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_8h6eueo F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sagtv6bs2sviu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(110));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplfc08pcq9dhq6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8h6eueo_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_8h6eueo F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sagtv6bs2sviu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(110));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplfc08pcq9dhq6), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cuciug8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_cuciug8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8cu87lmd6ng8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl84h7350ko1q9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cuciug8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_cuciug8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8cu87lmd6ng8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl84h7350ko1q9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_klj2nqm(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_klj2nqm F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sal83f6sn6m3n));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(77));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9ag92r71r0vm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_klj2nqm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_klj2nqm F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sal83f6sn6m3n));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(77));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9ag92r71r0vm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lcdfep5(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lcdfep5 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sa1fi6rhoit0d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_fq216g1((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tplsk8in0nloalf), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lcdfep5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lcdfep5 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sa1fi6rhoit0d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_fq216g1_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tplsk8in0nloalf), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lveqqdp(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lveqqdp F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9ap8gk0oj12e));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(72));
    gm_b16_8 t3 = gm_f_format_2kt92vg((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplggnuionimjk9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lveqqdp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lveqqdp F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9ap8gk0oj12e));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(72));
    gm_b16_8 t3 = gm_f_format_2kt92vg_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplggnuionimjk9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mgpfvh0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mgpfvh0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sm8t3g6c72ol4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldtaonf5laaam), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mgpfvh0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mgpfvh0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sm8t3g6c72ol4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldtaonf5laaam), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tv3i6qj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_tv3i6qj F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8075t766i1f0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplg7bh9jeid72i), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tv3i6qj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_tv3i6qj F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8075t766i1f0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplg7bh9jeid72i), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vjlriis(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vjlriis F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shgs4mhfo83d2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl73dfrd33duqe), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vjlriis_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vjlriis F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shgs4mhfo83d2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl73dfrd33duqe), t3);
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_param_442g4m9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_fresh_param_442g4m9 F;
    void * gm_l0; /* t */
    gm_b16_8 gm_l1; /* name */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 256);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 256) + 8));
    uint64_t x10 = t7;
    uint64_t r8 = (uint64_t)(x10 - ((uint64_t)1ULL)); bool o9 = r8 > x10;
    if (o9) gm_trap("integer overflow in `-`", gm_src0ih77f43mhf2, 303, 6);
    uint64_t t11 = r8;
    if (!((uint64_t)(t11) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src0ih77f43mhf2, 303, 5);
    uint32_t t12 = (uint32_t)t11;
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_param_442g4m9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_fresh_param_442g4m9 F;
    void * gm_l0; /* t */
    gm_b16_8 gm_l1; /* name */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 256);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 256) + 8));
    uint64_t x10 = t7;
    uint64_t r8 = (uint64_t)(x10 - ((uint64_t)1ULL)); bool o9 = r8 > x10;
    if (o9) gm_trap("integer overflow in `-`", gm_src0ih77f43mhf2, 303, 6);
    uint64_t t11 = r8;
    if (!((uint64_t)(t11) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src0ih77f43mhf2, 303, 5);
    uint32_t t12 = (uint32_t)t11;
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
inline __attribute__((aligned(4))) uint8_t gm_f_ident_is_uo88ron(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ident_is_uo88ron F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* name */
    gm_t08olq97rscn3 gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 103u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)6ULL));
            if (!t6) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t4) + 8) + 8), 32);
            gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
            gm_b16_8 t8 = gm_l1;
            uint8_t t9 = (gm_eq0iqiubfm7e(((uint8_t *)&t7), ((uint8_t *)&t8)));
            gm_l3 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l3 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t10 = gm_l3;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_effects_kind_uutbf9u(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_effects_kind_uutbf9u F;
    void * gm_l0; /* t */
    gm_t08olq97rscn3 gm_l1; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 87u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)6ULL));
            if (!t6) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l1), ((((uint8_t *)t4) + 8) + 8), 32);
            gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sgbumttiou4de));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(7));
            uint8_t t9 = (gm_eq0iqiubfm7e(((uint8_t *)&t7), ((uint8_t *)&t8)));
            gm_l2 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l2 = ((uint8_t)0);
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
inline __attribute__((aligned(4))) void gm_f_leave_module_scope_4hp5mc4(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_leave_module_scope_4hp5mc4 F;
    void * gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        memmove((((uint8_t *)t2) + 1824), ((uint8_t *)a1), 40);
    }
    {
        void * t3 = gm_l0;
        memmove((((uint8_t *)t3) + 1864), (((uint8_t *)a1) + 40), 40);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_0bj26n7(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0bj26n7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qmcc4fe();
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
inline __attribute__((aligned(4))) void gm_f_list_0bj26n7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0bj26n7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qmcc4fe();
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
inline __attribute__((aligned(4))) void gm_f_list_1jabh22(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1jabh22 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_f6g91fe();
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
inline __attribute__((aligned(4))) void gm_f_list_1jabh22_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1jabh22 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_f6g91fe();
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
inline __attribute__((aligned(4))) void gm_f_list_4kh12ib(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_4kh12ib F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s6l2ctu();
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
inline __attribute__((aligned(4))) void gm_f_list_4kh12ib_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_4kh12ib F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s6l2ctu();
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
inline __attribute__((aligned(4))) void gm_f_list_5kg5cjm_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5kg5cjm_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3jt8vgk_2();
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
inline __attribute__((aligned(4))) void gm_f_list_5kg5cjm_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5kg5cjm_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3jt8vgk_2();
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
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7s4om10 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r81t436();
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
inline __attribute__((aligned(4))) void gm_f_list_7s4om10_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7s4om10 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r81t436();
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
inline __attribute__((aligned(4))) void gm_f_list_af74s0q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_af74s0q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_he774nl();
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
inline __attribute__((aligned(4))) void gm_f_list_af74s0q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_af74s0q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_he774nl();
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
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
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
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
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
inline __attribute__((aligned(4))) void gm_f_list_jekodor(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jekodor F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s801pu6();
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
inline __attribute__((aligned(4))) void gm_f_list_jekodor_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jekodor F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s801pu6();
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
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nof7vfj F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rcd2jln();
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
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nof7vfj F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rcd2jln();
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
inline __attribute__((aligned(4))) void gm_f_list_oalq03d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_oalq03d F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8fnsr5h();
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
inline __attribute__((aligned(4))) void gm_f_list_oalq03d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_oalq03d F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8fnsr5h();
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
    void * t6 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kkc9chc5kb2)));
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
    void * t6 = gm_f_new_ve8bb01_2_sso7d0d((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kkc9chc5kb2)));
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_param_7010dt4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tnnjeerolos0a a2) {
    struct gm_fr_new_param_7010dt4 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* name */
    gm_tnnjeerolos0a gm_l2; /* kind */
    uint32_t gm_l3; /* id */
    GM_STACK_CHECK(&F, 196u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b16_8 t4 = gm_l1;
    uint32_t t5 = gm_f_fresh_param_442g4m9((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t5;
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 1264);
        gm_tnnjeerolos0a t8 = gm_l2;
        gm_trqfvmjtt4sij t9;
        gm_f_list_5kg5cjm_2((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tdtrcq4ju76rh t10;
        GM_ST(gm_tnnjeerolos0a, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 8), t9);
        gm_b0_1 t11 = gm_f_push_bth3krn((void *)NULL, cx, NULL, t7, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t12 = gm_l3;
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_param_7010dt4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tnnjeerolos0a a2) {
    struct gm_fr_new_param_7010dt4 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* name */
    gm_tnnjeerolos0a gm_l2; /* kind */
    uint32_t gm_l3; /* id */
    GM_STACK_CHECK(&F, 196u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b16_8 t4 = gm_l1;
    uint32_t t5 = gm_f_fresh_param_442g4m9_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t5;
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 1264);
        gm_tnnjeerolos0a t8 = gm_l2;
        gm_trqfvmjtt4sij t9;
        gm_f_list_5kg5cjm_2_sso7d0d((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tdtrcq4ju76rh t10;
        GM_ST(gm_tnnjeerolos0a, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 8), t9);
        gm_b0_1 t11 = gm_f_push_bth3krn_sso7d0d((void *)NULL, cx, NULL, t7, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t12 = gm_l3;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_v0p8ic9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_v0p8ic9_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0o3323p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dgpnm3t();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_58vn30g((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0o3323p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dgpnm3t();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_58vn30g_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9gv7k4m(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_9gv7k4m F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7od16il();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_a304ri6((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9gv7k4m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_9gv7k4m F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7od16il();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_a304ri6_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_b9c0fdf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_b9c0fdf F;
    void * gm_l0; /* l */
    gm_tm9oc6v1he136 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_tslvjbf();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ub69oip((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)a1), 32);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_b9c0fdf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_b9c0fdf F;
    void * gm_l0; /* l */
    gm_tm9oc6v1he136 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_tslvjbf();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ub69oip_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)a1), 32);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bth3krn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bth3krn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_2k4643t();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_lq604tk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bth3krn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bth3krn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_2k4643t();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_lq604tk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1) {
    struct gm_fr_push_h69n5fi F;
    void * gm_l0; /* l */
    gm_tplpbqf3duvn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_8fnsr5h();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1sqb3ir((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tplpbqf3duvn3 t15 = gm_l1;
    GM_ST(gm_tplpbqf3duvn3, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1) {
    struct gm_fr_push_h69n5fi F;
    void * gm_l0; /* l */
    gm_tplpbqf3duvn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_8fnsr5h();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1sqb3ir_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tplpbqf3duvn3 t15 = gm_l1;
    GM_ST(gm_tplpbqf3duvn3, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_im9d4ro F;
    void * gm_l0; /* l */
    uint32_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d914i5u();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2onqfca((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint32_t t15 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_im9d4ro F;
    void * gm_l0; /* l */
    uint32_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d914i5u();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2onqfca_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint32_t t15 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_push_k3l9nic F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j4iu2lk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = gm_l1;
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_push_k3l9nic F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j4iu2lk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = gm_l1;
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_k96mobn F;
    void * gm_l0; /* l */
    gm_tbgd14esf0jvi gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_s801pu6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_urfcki5((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)a1), 32);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k96mobn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_k96mobn F;
    void * gm_l0; /* l */
    gm_tbgd14esf0jvi gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_s801pu6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_urfcki5_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)a1), 32);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kiclmcn F;
    void * gm_l0; /* l */
    gm_tbgd14esf0jvi gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_jbu9fo3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8skjmj4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)a1), 32);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kiclmcn F;
    void * gm_l0; /* l */
    gm_tbgd14esf0jvi gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_jbu9fo3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8skjmj4_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)a1), 32);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mi6l2kj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_mi6l2kj F;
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
        gm_b16_8 t9 = gm_f_empty_slice_hii1vte();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8d45hjk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mi6l2kj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_mi6l2kj F;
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
        gm_b16_8 t9 = gm_f_empty_slice_hii1vte();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8d45hjk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o8u01sh F;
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
        gm_b16_8 t9 = gm_f_empty_slice_he774nl();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7sj41hq((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)&F.l1), 56);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o8u01sh F;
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
        gm_b16_8 t9 = gm_f_empty_slice_he774nl();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7sj41hq_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)&F.l1), 56);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_qkkb0em(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_qkkb0em F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s6l2ctu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5mao3rk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_qkkb0em_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_qkkb0em F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s6l2ctu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5mao3rk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1sqb3ir F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1sqb3ir F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2onqfca F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2onqfca F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_58vn30g F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_58vn30g F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5mao3rk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5mao3rk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5mao3rk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5mao3rk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7sj41hq F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7sj41hq F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8d45hjk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8d45hjk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8d45hjk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8d45hjk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8skjmj4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8skjmj4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a304ri6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_a304ri6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_a304ri6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_a304ri6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j4iu2lk F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j4iu2lk F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_lq604tk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_lq604tk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_lq604tk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_lq604tk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ub69oip(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ub69oip F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ub69oip_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ub69oip F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_urfcki5 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_urfcki5 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_v0p8ic9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_v0p8ic9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_restore_scope_edqq1v8 F;
    void * gm_l0; /* s */
    gm_t66j1im9ip128 gm_l1; /* mark */
    GM_STACK_CHECK_SHALLOW(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 1744);
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)a1));
    gm_f_truncate_7r782uc(t3, t4);
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 1784);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_f_truncate_daelje0(t6, t7);
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 1864);
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)a1) + 16));
    gm_f_truncate_dsb08pk(t9, t10);
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 1824);
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)a1) + 24));
    gm_f_truncate_upeumbt(t12, t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) uint32_t gm_f_template_9o92cvv(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_template_9o92cvv F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 176));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 176) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 292, 56);
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t3) + (uintptr_t)t5 * 4));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_template_instance_is_ovv1pcj(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_template_instance_is_ovv1pcj F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* k */
    void * gm_l2; /* eref */
    gm_t88rcucg1b7uk gm_l3; /* t */
    GM_STACK_CHECK(&F, 91u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 688));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 688) + 8));
    uint64_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcgr2mvgis129a, 181, 12);
    memmove(((uint8_t *)&F.l4), (((uint8_t *)t3) + (uintptr_t)t5 * 96), 96);
    void * t6 = gm_l0;
    void * t7 = (void *)((uint8_t *)&F.l4);
    void * t8 = gm_l2;
    gm_t88rcucg1b7uk t9 = gm_l3;
    uint8_t t10 = gm_f_template_probe_is_d1ep4c6((void *)NULL, cx, NULL, t6, t7, t8, t9);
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
inline __attribute__((aligned(4))) uint8_t gm_f_template_instance_is_ovv1pcj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_template_instance_is_ovv1pcj F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* k */
    void * gm_l2; /* eref */
    gm_t88rcucg1b7uk gm_l3; /* t */
    GM_STACK_CHECK(&F, 91u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 688));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 688) + 8));
    uint64_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcgr2mvgis129a, 181, 12);
    memmove(((uint8_t *)&F.l4), (((uint8_t *)t3) + (uintptr_t)t5 * 96), 96);
    void * t6 = gm_l0;
    void * t7 = (void *)((uint8_t *)&F.l4);
    void * t8 = gm_l2;
    gm_t88rcucg1b7uk t9 = gm_l3;
    uint8_t t10 = gm_f_template_probe_is_d1ep4c6_sso7d0d((void *)NULL, cx, NULL, t6, t7, t8, t9);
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
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_7r782uc F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_daelje0 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_dsb08pk F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_upeumbt F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 128)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_type_ty_9ph2gbr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_type_ty_9ph2gbr F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)6ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_type_ty_9ph2gbr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_type_ty_9ph2gbr F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)6ULL));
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
inline __attribute__((aligned(4))) void gm_f_unscope_type_params_bofhhep(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unscope_type_params_bofhhep F;
    void * gm_l0; /* s */
    gm_t66j1im9ip128 gm_l1; /* before */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_f_restore_scope_edqq1v8(t2, &(*(gm_t66j1im9ip128 *)((uint8_t *)a1)));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_walk_v858co7(void * a0, gm_csguankko4lmhd a1, gm_closure a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_walk_v858co7 F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 172u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    F.l2 = a2;
    gm_closure t2 = F.l2;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_closure t4 = t2;
    gm_node *ccx5 = t4.cx;
    void * t6 = t4.code;
    gm_b0_1 t7;
    if (GM_PTR_TAGGED(t6)) {
        ((void (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t6))(GM_CONV(gm_csguankko4lmhd, t3));
    } else {
        t7 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t6)(t4.env, ccx5, NULL, t3);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = F.l0;
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_tlehlk3mrhb8h t11;
    gm_f_kind_jcnt4hm((void *)&t11, t9, GM_CONV(gm_csguankko4lmhd, t10));
    F.l3 = t11;
    void * t12 = (void *)((uint8_t *)&F.l3);
    gm_closure t13 = ((gm_closure){(void *)gm_f_fn_9a1fl4j, (void *)&F.h, cx});
    gm_f_for_each_component_o5cuh7c(t12, t13);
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
inline __attribute__((aligned(4))) uint8_t gm_f_arg_may_unify_qmi580g(void * a0, const void * a1, const void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_arg_may_unify_qmi580g F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l3; /* x */
    gm_t88rcucg1b7uk gm_l4; /* y */
    gm_t428ue2u3hf5g gm_l5; /* x */
    gm_t428ue2u3hf5g gm_l6; /* y */
    gm_t88rcucg1b7uk gm_l7; /* t */
    GM_STACK_CHECK(&F, 314u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l2, a2, sizeof F.l2);
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    gm_tlehlk3mrhb8h gm_l14;
    {
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
            if (!t18) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
            gm_l3 = t19;
            {
                {
                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
                    if (!t21) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 8));
                    gm_l4 = t22;
                    void * t23 = gm_l0;
                    gm_t88rcucg1b7uk t24 = gm_l3;
                    gm_t88rcucg1b7uk t25 = gm_l4;
                    uint8_t t26 = gm_f_may_unify_0noeh56(t23, GM_CONV(gm_csguankko4lmhd, t24), GM_CONV(gm_csguankko4lmhd, t25));
                    gm_l9 = t26;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
                    if (!t28) {
                        goto gm_lb5;
                    }
                    void * t29 = gm_l0;
                    void * t30 = (void *)(((uint8_t *)t29) + 8);
                    gm_t88rcucg1b7uk t31 = gm_l3;
                    gm_f_kind_jcnt4hm((void *)&gm_l11, t30, GM_CONV(gm_csguankko4lmhd, t31));
                    {
                        {
                            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)19ULL));
                            if (!t33) {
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
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 253, 22);
                    }
gm_lb6:;
                    uint8_t t34 = gm_l10;
                    gm_l9 = t34;
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 251, 17);
            }
gm_lb3:;
            uint8_t t35 = gm_l9;
            gm_l8 = t35;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)1ULL));
            if (!t37) {
                goto gm_lb9;
            }
            memmove(((uint8_t *)&gm_l5), (((uint8_t *)a1) + 8), 32);
            {
                {
                    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                    if (!t39) {
                        goto gm_lb11;
                    }
                    memmove(((uint8_t *)&gm_l6), (((uint8_t *)&F.l2) + 8), 32);
                    void * t40 = (void *)((uint8_t *)&gm_l5);
                    void * t41 = (void *)((uint8_t *)&gm_l6);
                    int32_t t42 = gm_f_cmp_key_c6mirrv(t40, t41);
                    uint8_t t43 = ((t42 == ((int32_t)0LL)));
                    gm_l12 = t43;
                    goto gm_lb10;
                }
gm_lb11:;
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)0ULL));
                    if (!t45) {
                        goto gm_lb12;
                    }
                    gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 8));
                    gm_l7 = t46;
                    void * t47 = gm_l0;
                    void * t48 = (void *)(((uint8_t *)t47) + 8);
                    gm_t88rcucg1b7uk t49 = gm_l7;
                    gm_f_kind_jcnt4hm((void *)&gm_l14, t48, GM_CONV(gm_csguankko4lmhd, t49));
                    {
                        {
                            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)19ULL));
                            if (!t51) {
                                goto gm_lb14;
                            }
                            gm_l13 = ((uint8_t)1);
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            gm_l13 = ((uint8_t)0);
                            goto gm_lb13;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 257, 21);
                    }
gm_lb13:;
                    uint8_t t52 = gm_l13;
                    gm_l12 = t52;
                    goto gm_lb10;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 255, 18);
            }
gm_lb10:;
            uint8_t t53 = gm_l12;
            gm_l8 = t53;
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 250, 66);
    }
gm_lb1:;
    uint8_t t54 = gm_l8;
    F.ret = t54;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_arg_may_unify_qmi580g_c(void * a0, gm_toa2vhe3l4hfr a1, gm_toa2vhe3l4hfr a2) { return gm_f_arg_may_unify_qmi580g(a0, &a1, &a2); }
inline __attribute__((aligned(4))) uint8_t gm_f_array_kind_same_rl3epej(gm_tnnjeerolos0a a0, gm_tnnjeerolos0a a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_array_kind_same_rl3epej F;
    gm_tnnjeerolos0a gm_l0; /* a */
    gm_tnnjeerolos0a gm_l1; /* b */
    gm_t88rcucg1b7uk gm_l2; /* x */
    gm_t88rcucg1b7uk gm_l3; /* y */
    GM_STACK_CHECK_SHALLOW(&F, 111u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    uint8_t gm_l5;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_tnnjeerolos0a t11 = gm_l1;
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
            uint8_t t13 = (uint8_t)((t12 == ((uint8_t)0ULL)));
            gm_tnnjeerolos0a t14;
            GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)0ULL));
            gm_l4 = t13;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)1ULL));
            if (!t16) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l0) + 4));
            gm_l2 = t17;
            {
                {
                    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t19 = (uint8_t)(t18 == ((uint8_t)1ULL));
                    if (!t19) {
                        goto gm_lb5;
                    }
                    gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l1) + 4));
                    gm_l3 = t20;
                    gm_t88rcucg1b7uk t21 = gm_l2;
                    gm_t88rcucg1b7uk t22 = gm_l3;
                    uint8_t t23 = (gm_eq9m6mvtmgde(((uint8_t *)&t21), ((uint8_t *)&t22)));
                    gm_l5 = t23;
                    goto gm_lb4;
                }
gm_lb5:;
                gm_l5 = ((uint8_t)0);
            }
gm_lb4:;
            uint8_t t24 = gm_l5;
            gm_l4 = t24;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)2ULL));
            if (!t26) {
                goto gm_lb6;
            }
            gm_tnnjeerolos0a t27 = gm_l1;
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&t27) + 0));
            uint8_t t29 = (uint8_t)((t28 == ((uint8_t)2ULL)));
            gm_tnnjeerolos0a t30;
            GM_ST(uint8_t, (uint8_t *)&t30 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t30 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t30 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)2ULL));
            gm_l4 = t29;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)3ULL));
            if (!t32) {
                goto gm_lb7;
            }
            gm_tnnjeerolos0a t33 = gm_l1;
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&t33) + 0));
            uint8_t t35 = (uint8_t)((t34 == ((uint8_t)3ULL)));
            gm_tnnjeerolos0a t36;
            GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)3ULL));
            gm_l4 = t35;
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 243, 57);
    }
gm_lb1:;
    uint8_t t37 = gm_l4;
    F.ret = t37;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_check_clause_1b0dqf0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_check_clause_1b0dqf0 F;
    void * gm_l0; /* s */
    gm_t66j1im9ip128 gm_l4; /* scope */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l10; /* ids */
    void * gm_l11; /* body */
    void * gm_l12; /* c */
    gm_ttf6i6v1da8cm gm_l13; /* d */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* j */
    void * gm_l17; /* b */
    void * gm_l18; /* def */
    GM_STACK_CHECK(&F, 2847u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l19;
    {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 440));
        uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 440) + 8));
        uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)a1) + 40));
        if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcgr2mvgis129a, 296, 12);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t20) + (uintptr_t)t22 * 200), 200);
    }
    {
        void * t23 = gm_l0;
        gm_f_enter_module_scope_011vo5a((void *)&F.l3, (void *)NULL, cx, NULL, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t24 = gm_l0;
        gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 40));
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        gm_f_scope_type_params_2di4dm5((void *)&gm_l4, (void *)NULL, cx, NULL, t24, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t27;
        gm_f_list_af74s0q((void *)&t27, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t27;
    }
    gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 40));
    gm_l6 = t28;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t29 = gm_l7;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb1;
            }
            {
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t34 = gm_l7;
                {
                    {
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)t32) + (uintptr_t)t34 * 56), 56);
                        {
                            {
                                uint8_t t35 = (uint8_t)(((((uint8_t *)&F.l8) + 40))[4] != 0);
                                if (t35) {
                                    goto gm_lb7;
                                }
                                gm_l19 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l19 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 302, 12);
                        }
gm_lb6:;
                        uint8_t t36 = gm_l19;
                        if (t36) {
                            void * t37 = (void *)((uint8_t *)&F.l5);
                            gm_b0_1 t38 = gm_f_push_o8u01sh((void *)NULL, cx, NULL, t37, &(*(gm_t5v0c8ia6a5mo *)((uint8_t *)&F.l8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 301, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l7;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t40;
        }
    }
gm_lb1:;
    {
        void * t41 = gm_l0;
        uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)a1));
        gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 56));
        gm_tnpifv20irnph t44 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&F.l2) + 64));
        gm_t3jjh873ae1da t45;
        gm_f_fn_cx_hgvq15e((void *)&t45, (void *)NULL, cx, NULL, t41, t42, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t45;
    }
    uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)a1) + 40));
    gm_t9805qtonbsag t47;
    GM_ST(uint8_t, (uint8_t *)&t47 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t47 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t47), t46);
    ((uint8_t *)&t47)[4] = 1;
    GM_ST(gm_t9805qtonbsag, (((uint8_t *)&F.l9) + 160), t47);
    {
        gm_t9qkh0rsooc8d t48 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a1) + 44));
        gm_t9805qtonbsag t49;
        memset(&t49, 0, sizeof t49);
        uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)a1) + 40));
        gm_t9805qtonbsag t51;
        GM_ST(uint8_t, (uint8_t *)&t51 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t51 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t51), t50);
        ((uint8_t *)&t51)[4] = 1;
        gm_tkn42u7na3t81 t52;
        memset(&t52, 0, sizeof t52);
        gm_tjvtgq0p0sehv t53;
        memset(&t53, 0, sizeof t53);
        gm_tkn42u7na3t81 t54;
        memset(&t54, 0, sizeof t54);
        gm_tiilmfd16v3fc t55 = GM_LD(gm_tiilmfd16v3fc, (((uint8_t *)a1) + 48));
        gm_tqu3m2l3n8mnc t56;
        GM_ST(uint8_t, (uint8_t *)&t56 + 25, 0);
        GM_ST(uint16_t, (uint8_t *)&t56 + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&t56 + 28, 0);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t56), t55);
        ((uint8_t *)&t56)[24] = 1;
        gm_tnqmlaad6uchl t57;
        GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t57 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t57 + 0), t48);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t57 + 4), t49);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t57 + 12), t51);
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t57 + 20), t52);
        GM_ST(gm_tjvtgq0p0sehv, ((uint8_t *)&t57 + 32), t53);
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t57 + 72), t54);
        GM_ST(gm_tqu3m2l3n8mnc, ((uint8_t *)&t57 + 80), t56);
        gm_t403eokj7ifg9 t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 113, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 114, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 116, 0);
        GM_ST(gm_tnqmlaad6uchl, ((uint8_t *)&t58), t57);
        ((uint8_t *)&t58)[112] = 1;
        GM_ST(gm_t403eokj7ifg9, (((uint8_t *)&F.l9) + 184), t58);
    }
    gm_b16_8 t59 = gm_f_empty_slice_d914i5u();
    gm_l10 = t59;
    void * t60 = gm_l0;
    gm_tl874t2atnlh3 t61 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 16));
    void * t62 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t60, t61);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t62;
    {
        {
            uint8_t t63 = (uint8_t)(GM_LD(void *, (((uint8_t *)a1) + 8)) != 0);
            if (!t63) {
                goto gm_lb10;
            }
            void * t64 = GM_LD(void *, (((uint8_t *)a1) + 8));
            gm_l12 = t64;
            void * t65 = gm_l12;
            uint64_t t66 = GM_LD(uint64_t, ((((uint8_t *)t65) + 32) + 8));
            uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
            uint8_t t68 = (!(t66 == t67));
            if (t68) {
                void * t69 = (void *)((uint8_t *)&F.l9);
                void * t70 = gm_l12;
                gm_tl874t2atnlh3 t71 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t70) + 56));
                void * t72 = gm_l12;
                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)t72));
                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                gm_t3877pk7lv748 t75;
                GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t73);
                GM_ST(uint64_t, ((uint8_t *)&t75 + 16), t74);
                gm_b16_8 t76 = gm_f_format_lveqqdp((void *)NULL, cx, NULL, &t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
                gm_b0_1 t78 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t69, t71, t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t79 = (void *)((uint8_t *)&F.l9);
            void * t80 = gm_l12;
            gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
            gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
            gm_b16_8 t83 = gm_f_declare_clause_params_7bqbscg((void *)NULL, cx, NULL, t79, t80, t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t83;
            void * t84 = (void *)((uint8_t *)&F.l9);
            void * t85 = gm_l12;
            gm_t9qkh0rsooc8d t86 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a1) + 44));
            gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 56));
            void * t88 = gm_f_clause_value_tpeb80m((void *)NULL, cx, NULL, t84, t85, t86, t87);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t88;
            goto gm_lb9;
        }
gm_lb10:;
        {
            {
                uint8_t t89 = (uint8_t)(((((uint8_t *)a1) + 16))[16] != 0);
                if (!t89) {
                    goto gm_lb12;
                }
                gm_ttf6i6v1da8cm t90 = GM_LD(gm_ttf6i6v1da8cm, (((uint8_t *)a1) + 16));
                gm_l13 = t90;
                void * t91 = (void *)((uint8_t *)&F.l9);
                gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
                gm_tl874t2atnlh3 t94 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 16));
                gm_b16_8 t95 = gm_f_default_clause_params_s132h0h((void *)NULL, cx, NULL, t91, t93, t94);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t95;
                void * t96 = (void *)((uint8_t *)&F.l9);
                void * t97 = GM_LD(void *, ((uint8_t *)&gm_l13));
                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                gm_t88rcucg1b7uk t99 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 56));
                void * t100 = gm_f_default_clause_value_9dh5kam((void *)NULL, cx, NULL, t96, t97, t98, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t100;
                goto gm_lb11;
            }
gm_lb12:;
        }
gm_lb11:;
    }
gm_lb9:;
    gm_l15 = ((uint64_t)0ULL);
    void * t101 = gm_l0;
    uint64_t t102 = GM_LD(uint64_t, ((((uint8_t *)t101) + 816) + 8));
    gm_l14 = t102;
    {
        for (;;) {
            uint64_t t103 = gm_l15;
            uint64_t t104 = gm_l14;
            uint8_t t105 = (t103 < t104);
            if (!t105) {
                goto gm_lb13;
            }
            {
                {
                    {
                        uint64_t t106 = gm_l15;
                        gm_l16 = t106;
                        void * t107 = gm_l0;
                        void * t108 = GM_LD(void *, (((uint8_t *)t107) + 816));
                        uint64_t t109 = GM_LD(uint64_t, ((((uint8_t *)t107) + 816) + 8));
                        uint64_t t110 = gm_l16;
                        if ((uintptr_t)t110 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t110, t109, gm_srcgr2mvgis129a, 321, 15);
                        void * t111 = (void *)(((uint8_t *)t108) + (uintptr_t)t110 * 20);
                        gm_l17 = t111;
                        void * t112 = gm_l17;
                        uint32_t t113 = GM_LD(uint32_t, ((uint8_t *)t112));
                        uint32_t t114 = GM_LD(uint32_t, (((uint8_t *)a1) + 40));
                        uint8_t t115 = ((t113 == t114));
                        if (t115) {
                            void * t116 = gm_l17;
                            void * t117 = (void *)((uint8_t *)&F.l9);
                            void * t118 = gm_l17;
                            gm_t88rcucg1b7uk t119 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t118) + 4));
                            void * t120 = gm_l17;
                            gm_tl874t2atnlh3 t121 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t120) + 8));
                            gm_t88rcucg1b7uk t122 = gm_f_settle_h9ikvs5((void *)NULL, cx, NULL, t117, t119, t121);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t116) + 4), t122);
                        }
                        goto gm_lb16;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 320, 5);
                }
gm_lb16:;
            }
gm_lb15:;
            uint64_t t123 = gm_l15;
            uint64_t t124 = (uint64_t)((uint64_t)t123 + (uint64_t)((uint64_t)1ULL));
            gm_l15 = t124;
        }
    }
gm_lb13:;
    void * t125 = (void *)((uint8_t *)&F.l9);
    void * t126 = gm_l11;
    gm_b0_1 t127 = gm_f_finish_m8t0599((void *)NULL, cx, NULL, t125, t126);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t128 = gm_l0;
    void * t129 = GM_LD(void *, (((uint8_t *)t128) + 480));
    uint64_t t130 = GM_LD(uint64_t, ((((uint8_t *)t128) + 480) + 8));
    uint32_t t131 = GM_LD(uint32_t, (((uint8_t *)a1) + 40));
    if ((uintptr_t)t131 >= (uintptr_t)(t130)) gm_trap_index((uintptr_t)t131, t130, gm_srcgr2mvgis129a, 325, 13);
    void * t132 = (void *)(((uint8_t *)t129) + (uintptr_t)t131 * 64);
    gm_l18 = t132;
    void * t133 = gm_l18;
    gm_b16_8 t134 = gm_l10;
    GM_ST(gm_b16_8, (((uint8_t *)t133) + 8), t134);
    void * t135 = gm_l18;
    gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
    GM_ST(gm_b16_8, (((uint8_t *)t135) + 24), t136);
    void * t137 = gm_l18;
    void * t138 = gm_l11;
    GM_ST(void *, (((uint8_t *)t137) + 40), t138);
    {
        void * t139 = gm_l0;
        gm_f_unscope_type_params_bofhhep(t139, &(*(gm_t66j1im9ip128 *)((uint8_t *)&gm_l4)));
    }
    {
        void * t140 = gm_l0;
        gm_f_leave_module_scope_4hp5mc4(t140, &(*(gm_td7pkamr64l0c *)((uint8_t *)&F.l3)));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_check_clause_1b0dqf0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_check_clause_1b0dqf0 F;
    void * gm_l0; /* s */
    gm_t66j1im9ip128 gm_l4; /* scope */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l10; /* ids */
    void * gm_l11; /* body */
    void * gm_l12; /* c */
    gm_ttf6i6v1da8cm gm_l13; /* d */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* j */
    void * gm_l17; /* b */
    void * gm_l18; /* def */
    GM_STACK_CHECK(&F, 2847u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l19;
    {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 440));
        uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 440) + 8));
        uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)a1) + 40));
        if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcgr2mvgis129a, 296, 12);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t20) + (uintptr_t)t22 * 200), 200);
    }
    {
        void * t23 = gm_l0;
        gm_f_enter_module_scope_011vo5a_sso7d0d((void *)&F.l3, (void *)NULL, cx, NULL, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t24 = gm_l0;
        gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 40));
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        gm_f_scope_type_params_2di4dm5_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t24, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t27;
        gm_f_list_af74s0q_sso7d0d((void *)&t27, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t27;
    }
    gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 40));
    gm_l6 = t28;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t29 = gm_l7;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb1;
            }
            {
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t34 = gm_l7;
                {
                    {
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)t32) + (uintptr_t)t34 * 56), 56);
                        {
                            {
                                uint8_t t35 = (uint8_t)(((((uint8_t *)&F.l8) + 40))[4] != 0);
                                if (t35) {
                                    goto gm_lb7;
                                }
                                gm_l19 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l19 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 302, 12);
                        }
gm_lb6:;
                        uint8_t t36 = gm_l19;
                        if (t36) {
                            void * t37 = (void *)((uint8_t *)&F.l5);
                            gm_b0_1 t38 = gm_f_push_o8u01sh_sso7d0d((void *)NULL, cx, NULL, t37, &(*(gm_t5v0c8ia6a5mo *)((uint8_t *)&F.l8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 301, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l7;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t40;
        }
    }
gm_lb1:;
    {
        void * t41 = gm_l0;
        uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)a1));
        gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 56));
        gm_tnpifv20irnph t44 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&F.l2) + 64));
        gm_t3jjh873ae1da t45;
        gm_f_fn_cx_hgvq15e_sso7d0d((void *)&t45, (void *)NULL, cx, NULL, t41, t42, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t45;
    }
    uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)a1) + 40));
    gm_t9805qtonbsag t47;
    GM_ST(uint8_t, (uint8_t *)&t47 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t47 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t47), t46);
    ((uint8_t *)&t47)[4] = 1;
    GM_ST(gm_t9805qtonbsag, (((uint8_t *)&F.l9) + 160), t47);
    {
        gm_t9qkh0rsooc8d t48 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a1) + 44));
        gm_t9805qtonbsag t49;
        memset(&t49, 0, sizeof t49);
        uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)a1) + 40));
        gm_t9805qtonbsag t51;
        GM_ST(uint8_t, (uint8_t *)&t51 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t51 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t51), t50);
        ((uint8_t *)&t51)[4] = 1;
        gm_tkn42u7na3t81 t52;
        memset(&t52, 0, sizeof t52);
        gm_tjvtgq0p0sehv t53;
        memset(&t53, 0, sizeof t53);
        gm_tkn42u7na3t81 t54;
        memset(&t54, 0, sizeof t54);
        gm_tiilmfd16v3fc t55 = GM_LD(gm_tiilmfd16v3fc, (((uint8_t *)a1) + 48));
        gm_tqu3m2l3n8mnc t56;
        GM_ST(uint8_t, (uint8_t *)&t56 + 25, 0);
        GM_ST(uint16_t, (uint8_t *)&t56 + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&t56 + 28, 0);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t56), t55);
        ((uint8_t *)&t56)[24] = 1;
        gm_tnqmlaad6uchl t57;
        GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t57 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t57 + 0), t48);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t57 + 4), t49);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t57 + 12), t51);
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t57 + 20), t52);
        GM_ST(gm_tjvtgq0p0sehv, ((uint8_t *)&t57 + 32), t53);
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t57 + 72), t54);
        GM_ST(gm_tqu3m2l3n8mnc, ((uint8_t *)&t57 + 80), t56);
        gm_t403eokj7ifg9 t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 113, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 114, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 116, 0);
        GM_ST(gm_tnqmlaad6uchl, ((uint8_t *)&t58), t57);
        ((uint8_t *)&t58)[112] = 1;
        GM_ST(gm_t403eokj7ifg9, (((uint8_t *)&F.l9) + 184), t58);
    }
    gm_b16_8 t59 = gm_f_empty_slice_d914i5u();
    gm_l10 = t59;
    void * t60 = gm_l0;
    gm_tl874t2atnlh3 t61 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 16));
    void * t62 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t60, t61);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t62;
    {
        {
            uint8_t t63 = (uint8_t)(GM_LD(void *, (((uint8_t *)a1) + 8)) != 0);
            if (!t63) {
                goto gm_lb10;
            }
            void * t64 = GM_LD(void *, (((uint8_t *)a1) + 8));
            gm_l12 = t64;
            void * t65 = gm_l12;
            uint64_t t66 = GM_LD(uint64_t, ((((uint8_t *)t65) + 32) + 8));
            uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
            uint8_t t68 = (!(t66 == t67));
            if (t68) {
                void * t69 = (void *)((uint8_t *)&F.l9);
                void * t70 = gm_l12;
                gm_tl874t2atnlh3 t71 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t70) + 56));
                void * t72 = gm_l12;
                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)t72));
                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                gm_t3877pk7lv748 t75;
                GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t73);
                GM_ST(uint64_t, ((uint8_t *)&t75 + 16), t74);
                gm_b16_8 t76 = gm_f_format_lveqqdp_sso7d0d((void *)NULL, cx, NULL, &t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
                gm_b0_1 t78 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t69, t71, t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t79 = (void *)((uint8_t *)&F.l9);
            void * t80 = gm_l12;
            gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
            gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
            gm_b16_8 t83 = gm_f_declare_clause_params_7bqbscg_sso7d0d((void *)NULL, cx, NULL, t79, t80, t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t83;
            void * t84 = (void *)((uint8_t *)&F.l9);
            void * t85 = gm_l12;
            gm_t9qkh0rsooc8d t86 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a1) + 44));
            gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 56));
            void * t88 = gm_f_clause_value_tpeb80m_sso7d0d((void *)NULL, cx, NULL, t84, t85, t86, t87);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t88;
            goto gm_lb9;
        }
gm_lb10:;
        {
            {
                uint8_t t89 = (uint8_t)(((((uint8_t *)a1) + 16))[16] != 0);
                if (!t89) {
                    goto gm_lb12;
                }
                gm_ttf6i6v1da8cm t90 = GM_LD(gm_ttf6i6v1da8cm, (((uint8_t *)a1) + 16));
                gm_l13 = t90;
                void * t91 = (void *)((uint8_t *)&F.l9);
                gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
                gm_tl874t2atnlh3 t94 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 16));
                gm_b16_8 t95 = gm_f_default_clause_params_s132h0h_sso7d0d((void *)NULL, cx, NULL, t91, t93, t94);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t95;
                void * t96 = (void *)((uint8_t *)&F.l9);
                void * t97 = GM_LD(void *, ((uint8_t *)&gm_l13));
                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                gm_t88rcucg1b7uk t99 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l2) + 56));
                void * t100 = gm_f_default_clause_value_9dh5kam_sso7d0d((void *)NULL, cx, NULL, t96, t97, t98, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t100;
                goto gm_lb11;
            }
gm_lb12:;
        }
gm_lb11:;
    }
gm_lb9:;
    gm_l15 = ((uint64_t)0ULL);
    void * t101 = gm_l0;
    uint64_t t102 = GM_LD(uint64_t, ((((uint8_t *)t101) + 816) + 8));
    gm_l14 = t102;
    {
        for (;;) {
            uint64_t t103 = gm_l15;
            uint64_t t104 = gm_l14;
            uint8_t t105 = (t103 < t104);
            if (!t105) {
                goto gm_lb13;
            }
            {
                {
                    {
                        uint64_t t106 = gm_l15;
                        gm_l16 = t106;
                        void * t107 = gm_l0;
                        void * t108 = GM_LD(void *, (((uint8_t *)t107) + 816));
                        uint64_t t109 = GM_LD(uint64_t, ((((uint8_t *)t107) + 816) + 8));
                        uint64_t t110 = gm_l16;
                        if ((uintptr_t)t110 >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)t110, t109, gm_srcgr2mvgis129a, 321, 15);
                        void * t111 = (void *)(((uint8_t *)t108) + (uintptr_t)t110 * 20);
                        gm_l17 = t111;
                        void * t112 = gm_l17;
                        uint32_t t113 = GM_LD(uint32_t, ((uint8_t *)t112));
                        uint32_t t114 = GM_LD(uint32_t, (((uint8_t *)a1) + 40));
                        uint8_t t115 = ((t113 == t114));
                        if (t115) {
                            void * t116 = gm_l17;
                            void * t117 = (void *)((uint8_t *)&F.l9);
                            void * t118 = gm_l17;
                            gm_t88rcucg1b7uk t119 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t118) + 4));
                            void * t120 = gm_l17;
                            gm_tl874t2atnlh3 t121 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t120) + 8));
                            gm_t88rcucg1b7uk t122 = gm_f_settle_h9ikvs5_sso7d0d((void *)NULL, cx, NULL, t117, t119, t121);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t116) + 4), t122);
                        }
                        goto gm_lb16;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 320, 5);
                }
gm_lb16:;
            }
gm_lb15:;
            uint64_t t123 = gm_l15;
            uint64_t t124 = (uint64_t)((uint64_t)t123 + (uint64_t)((uint64_t)1ULL));
            gm_l15 = t124;
        }
    }
gm_lb13:;
    void * t125 = (void *)((uint8_t *)&F.l9);
    void * t126 = gm_l11;
    gm_b0_1 t127 = gm_f_finish_m8t0599_sso7d0d((void *)NULL, cx, NULL, t125, t126);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t128 = gm_l0;
    void * t129 = GM_LD(void *, (((uint8_t *)t128) + 480));
    uint64_t t130 = GM_LD(uint64_t, ((((uint8_t *)t128) + 480) + 8));
    uint32_t t131 = GM_LD(uint32_t, (((uint8_t *)a1) + 40));
    if ((uintptr_t)t131 >= (uintptr_t)(t130)) gm_trap_index((uintptr_t)t131, t130, gm_srcgr2mvgis129a, 325, 13);
    void * t132 = (void *)(((uint8_t *)t129) + (uintptr_t)t131 * 64);
    gm_l18 = t132;
    void * t133 = gm_l18;
    gm_b16_8 t134 = gm_l10;
    GM_ST(gm_b16_8, (((uint8_t *)t133) + 8), t134);
    void * t135 = gm_l18;
    gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
    GM_ST(gm_b16_8, (((uint8_t *)t135) + 24), t136);
    void * t137 = gm_l18;
    void * t138 = gm_l11;
    GM_ST(void *, (((uint8_t *)t137) + 40), t138);
    {
        void * t139 = gm_l0;
        gm_f_unscope_type_params_bofhhep(t139, &(*(gm_t66j1im9ip128 *)((uint8_t *)&gm_l4)));
    }
    {
        void * t140 = gm_l0;
        gm_f_leave_module_scope_4hp5mc4(t140, &(*(gm_td7pkamr64l0c *)((uint8_t *)&F.l3)));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_check_decl_breaks_pk9cnmn(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_decl_breaks_pk9cnmn F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tekl8c9g34a9k gm_l4; /* w */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* d */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint32_t gm_l10; /* f */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_taqu3436kubri gm_l13; /* b */
    GM_STACK_CHECK(&F, 1137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_trqfvmjtt4sij t22;
    gm_f_list_7s4om10((void *)&t22, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t22;
    void * t23 = gm_l0;
    gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)t23) + 856));
    gm_l2 = t24;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t25 = gm_l3;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                void * t28 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t30 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t28) + (uintptr_t)t30 * 32), 32);
                        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                        gm_l5 = t31;
                        gm_l6 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t32 = gm_l6;
                                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint8_t t34 = (t32 < t33);
                                if (!t34) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t37 = gm_l6;
                                    {
                                        {
                                            uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)t35) + (uintptr_t)t37 * 4));
                                            gm_l7 = t38;
                                            void * t39 = gm_l0;
                                            void * t40 = GM_LD(void *, (((uint8_t *)t39) + 640));
                                            uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 640) + 8));
                                            uint32_t t42 = gm_l7;
                                            if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srcgr2mvgis129a, 339, 22);
                                            gm_b16_8 t43 = GM_LD(gm_b16_8, ((((uint8_t *)t40) + (uintptr_t)t42 * 72) + 48));
                                            gm_l8 = t43;
                                            gm_l9 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t44 = gm_l9;
                                                    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                    uint8_t t46 = (t44 < t45);
                                                    if (!t46) {
                                                        goto gm_lb11;
                                                    }
                                                    {
                                                        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                        uint64_t t49 = gm_l9;
                                                        {
                                                            {
                                                                uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)t47) + (uintptr_t)t49 * 4));
                                                                gm_l10 = t50;
                                                                void * t51 = gm_l0;
                                                                gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)t51) + 816));
                                                                gm_l11 = t52;
                                                                gm_l12 = ((uint64_t)0ULL);
                                                                {
                                                                    for (;;) {
                                                                        uint64_t t53 = gm_l12;
                                                                        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                                        uint8_t t55 = (t53 < t54);
                                                                        if (!t55) {
                                                                            goto gm_lb16;
                                                                        }
                                                                        {
                                                                            void * t56 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                                                            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                                            uint64_t t58 = gm_l12;
                                                                            {
                                                                                {
                                                                                    {
                                                                                        memmove(((uint8_t *)&gm_l13), (((uint8_t *)t56) + (uintptr_t)t58 * 20), 20);
                                                                                    }
                                                                                    uint32_t t59 = GM_LD(uint32_t, ((uint8_t *)&gm_l13));
                                                                                    uint32_t t60 = gm_l10;
                                                                                    uint8_t t61 = (!(t59 == t60));
                                                                                    if (t61) {
                                                                                        gm_l15 = ((uint8_t)1);
                                                                                    } else {
                                                                                        gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l13) + 4));
                                                                                        gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l4) + 16));
                                                                                        uint8_t t64 = (gm_eq9m6mvtmgde(((uint8_t *)&t62), ((uint8_t *)&t63)));
                                                                                        gm_l15 = t64;
                                                                                    }
                                                                                    uint8_t t65 = gm_l15;
                                                                                    if (t65) {
                                                                                        goto gm_lb18;
                                                                                    }
                                                                                    {
                                                                                        void * t66 = gm_l0;
                                                                                        void * t67 = (void *)(((uint8_t *)t66) + 8);
                                                                                        gm_t88rcucg1b7uk t68 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l13) + 4));
                                                                                        gm_tlehlk3mrhb8h t69;
                                                                                        gm_f_kind_jcnt4hm((void *)&t69, t67, GM_CONV(gm_csguankko4lmhd, t68));
                                                                                        uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&t69) + 0));
                                                                                        uint8_t t71 = (uint8_t)((t70 == ((uint8_t)5ULL)));
                                                                                        gm_tlehlk3mrhb8h t72;
                                                                                        memset(&t72, 0, sizeof t72);
                                                                                        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)5ULL));
                                                                                        if (t71) {
                                                                                            gm_l17 = ((uint8_t)1);
                                                                                        } else {
                                                                                            void * t73 = gm_l0;
                                                                                            void * t74 = (void *)(((uint8_t *)t73) + 8);
                                                                                            gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l13) + 4));
                                                                                            uint8_t t76 = gm_f_is_error_8k27gd1(t74, GM_CONV(gm_csguankko4lmhd, t75));
                                                                                            gm_l17 = t76;
                                                                                        }
                                                                                    }
                                                                                    uint8_t t77 = gm_l17;
                                                                                    if (t77) {
                                                                                        gm_l16 = ((uint8_t)1);
                                                                                    } else {
                                                                                        gm_tl874t2atnlh3 t78 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 8));
                                                                                        gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                                                                                        uint8_t t80 = 0;
                                                                                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t79) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t79))) + i * 12, ((uint8_t *)&t78))) { t80 = 1; break; }
                                                                                        uint8_t t81 = (uint8_t)(t80);
                                                                                        gm_l16 = t81;
                                                                                    }
                                                                                    uint8_t t82 = gm_l16;
                                                                                    if (t82) {
                                                                                        goto gm_lb18;
                                                                                    }
                                                                                    void * t83 = (void *)((uint8_t *)&F.l1);
                                                                                    gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 8));
                                                                                    gm_b0_1 t85 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t83, t84);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    {
                                                                                        gm_tl874t2atnlh3 t86 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 8));
                                                                                        void * t87 = gm_l0;
                                                                                        gm_t88rcucg1b7uk t88 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l13) + 4));
                                                                                        gm_b16_8 t89 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t87, t88);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        void * t90 = gm_l0;
                                                                                        gm_t88rcucg1b7uk t91 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l4) + 16));
                                                                                        gm_b16_8 t92 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t90, t91);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        gm_t6j6smj7qoctu t93;
                                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t89);
                                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t93 + 16), t92);
                                                                                        gm_b16_8 t94 = gm_f_format_klj2nqm((void *)NULL, cx, NULL, &t93);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&t94));
                                                                                        gm_t4gut2c9fj1kt t96;
                                                                                        gm_f_error_s6hn871((void *)&t96, (void *)NULL, cx, NULL, t86, t95);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        F.l14 = t96;
                                                                                    }
                                                                                    void * t97 = (void *)((uint8_t *)&F.l14);
                                                                                    gm_tl874t2atnlh3 t98 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 20));
                                                                                    gm_b16_8 t99;
                                                                                    GM_ST(void *, (uint8_t *)&t99, (void *)(gm_sgjkgsqdq34nu));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(36));
                                                                                    gm_b0_1 t100 = gm_f_add_label_50fj7vv((void *)NULL, cx, NULL, t97, t98, t99);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    {
                                                                                        void * t101 = gm_l0;
                                                                                        gm_b0_1 t102 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t101, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l14)));
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                    }
                                                                                    goto gm_lb19;
                                                                                }
gm_lb20:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 340, 17);
                                                                            }
gm_lb19:;
                                                                        }
gm_lb18:;
                                                                        uint64_t t103 = gm_l12;
                                                                        uint64_t t104 = (uint64_t)((uint64_t)t103 + (uint64_t)((uint64_t)1ULL));
                                                                        gm_l12 = t104;
                                                                    }
                                                                }
gm_lb16:;
                                                                goto gm_lb14;
                                                            }
gm_lb15:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 339, 13);
                                                        }
gm_lb14:;
                                                    }
gm_lb13:;
                                                    uint64_t t105 = gm_l9;
                                                    uint64_t t106 = (uint64_t)((uint64_t)t105 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l9 = t106;
                                                }
                                            }
gm_lb11:;
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 338, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t107 = gm_l6;
                                uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
                                gm_l6 = t108;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 337, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t109 = gm_l3;
            uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t110;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_check_decl_breaks_pk9cnmn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_decl_breaks_pk9cnmn F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tekl8c9g34a9k gm_l4; /* w */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* d */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint32_t gm_l10; /* f */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_taqu3436kubri gm_l13; /* b */
    GM_STACK_CHECK(&F, 1137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_trqfvmjtt4sij t22;
    gm_f_list_7s4om10_sso7d0d((void *)&t22, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t22;
    void * t23 = gm_l0;
    gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)t23) + 856));
    gm_l2 = t24;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t25 = gm_l3;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                void * t28 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t30 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t28) + (uintptr_t)t30 * 32), 32);
                        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                        gm_l5 = t31;
                        gm_l6 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t32 = gm_l6;
                                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint8_t t34 = (t32 < t33);
                                if (!t34) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t37 = gm_l6;
                                    {
                                        {
                                            uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)t35) + (uintptr_t)t37 * 4));
                                            gm_l7 = t38;
                                            void * t39 = gm_l0;
                                            void * t40 = GM_LD(void *, (((uint8_t *)t39) + 640));
                                            uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 640) + 8));
                                            uint32_t t42 = gm_l7;
                                            if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srcgr2mvgis129a, 339, 22);
                                            gm_b16_8 t43 = GM_LD(gm_b16_8, ((((uint8_t *)t40) + (uintptr_t)t42 * 72) + 48));
                                            gm_l8 = t43;
                                            gm_l9 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t44 = gm_l9;
                                                    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                    uint8_t t46 = (t44 < t45);
                                                    if (!t46) {
                                                        goto gm_lb11;
                                                    }
                                                    {
                                                        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                        uint64_t t49 = gm_l9;
                                                        {
                                                            {
                                                                uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)t47) + (uintptr_t)t49 * 4));
                                                                gm_l10 = t50;
                                                                void * t51 = gm_l0;
                                                                gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)t51) + 816));
                                                                gm_l11 = t52;
                                                                gm_l12 = ((uint64_t)0ULL);
                                                                {
                                                                    for (;;) {
                                                                        uint64_t t53 = gm_l12;
                                                                        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                                        uint8_t t55 = (t53 < t54);
                                                                        if (!t55) {
                                                                            goto gm_lb16;
                                                                        }
                                                                        {
                                                                            void * t56 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                                                            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                                            uint64_t t58 = gm_l12;
                                                                            {
                                                                                {
                                                                                    {
                                                                                        memmove(((uint8_t *)&gm_l13), (((uint8_t *)t56) + (uintptr_t)t58 * 20), 20);
                                                                                    }
                                                                                    uint32_t t59 = GM_LD(uint32_t, ((uint8_t *)&gm_l13));
                                                                                    uint32_t t60 = gm_l10;
                                                                                    uint8_t t61 = (!(t59 == t60));
                                                                                    if (t61) {
                                                                                        gm_l15 = ((uint8_t)1);
                                                                                    } else {
                                                                                        gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l13) + 4));
                                                                                        gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l4) + 16));
                                                                                        uint8_t t64 = (gm_eq9m6mvtmgde(((uint8_t *)&t62), ((uint8_t *)&t63)));
                                                                                        gm_l15 = t64;
                                                                                    }
                                                                                    uint8_t t65 = gm_l15;
                                                                                    if (t65) {
                                                                                        goto gm_lb18;
                                                                                    }
                                                                                    {
                                                                                        void * t66 = gm_l0;
                                                                                        void * t67 = (void *)(((uint8_t *)t66) + 8);
                                                                                        gm_t88rcucg1b7uk t68 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l13) + 4));
                                                                                        gm_tlehlk3mrhb8h t69;
                                                                                        gm_f_kind_jcnt4hm((void *)&t69, t67, GM_CONV(gm_csguankko4lmhd, t68));
                                                                                        uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&t69) + 0));
                                                                                        uint8_t t71 = (uint8_t)((t70 == ((uint8_t)5ULL)));
                                                                                        gm_tlehlk3mrhb8h t72;
                                                                                        memset(&t72, 0, sizeof t72);
                                                                                        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)5ULL));
                                                                                        if (t71) {
                                                                                            gm_l17 = ((uint8_t)1);
                                                                                        } else {
                                                                                            void * t73 = gm_l0;
                                                                                            void * t74 = (void *)(((uint8_t *)t73) + 8);
                                                                                            gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l13) + 4));
                                                                                            uint8_t t76 = gm_f_is_error_8k27gd1(t74, GM_CONV(gm_csguankko4lmhd, t75));
                                                                                            gm_l17 = t76;
                                                                                        }
                                                                                    }
                                                                                    uint8_t t77 = gm_l17;
                                                                                    if (t77) {
                                                                                        gm_l16 = ((uint8_t)1);
                                                                                    } else {
                                                                                        gm_tl874t2atnlh3 t78 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 8));
                                                                                        gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                                                                                        uint8_t t80 = 0;
                                                                                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t79) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t79))) + i * 12, ((uint8_t *)&t78))) { t80 = 1; break; }
                                                                                        uint8_t t81 = (uint8_t)(t80);
                                                                                        gm_l16 = t81;
                                                                                    }
                                                                                    uint8_t t82 = gm_l16;
                                                                                    if (t82) {
                                                                                        goto gm_lb18;
                                                                                    }
                                                                                    void * t83 = (void *)((uint8_t *)&F.l1);
                                                                                    gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 8));
                                                                                    gm_b0_1 t85 = gm_f_push_0mk7udh_sso7d0d((void *)NULL, cx, NULL, t83, t84);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    {
                                                                                        gm_tl874t2atnlh3 t86 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 8));
                                                                                        void * t87 = gm_l0;
                                                                                        gm_t88rcucg1b7uk t88 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l13) + 4));
                                                                                        gm_b16_8 t89 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t87, t88);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        void * t90 = gm_l0;
                                                                                        gm_t88rcucg1b7uk t91 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l4) + 16));
                                                                                        gm_b16_8 t92 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t90, t91);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        gm_t6j6smj7qoctu t93;
                                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t89);
                                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t93 + 16), t92);
                                                                                        gm_b16_8 t94 = gm_f_format_klj2nqm_sso7d0d((void *)NULL, cx, NULL, &t93);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&t94));
                                                                                        gm_t4gut2c9fj1kt t96;
                                                                                        gm_f_error_s6hn871_sso7d0d((void *)&t96, (void *)NULL, cx, NULL, t86, t95);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        F.l14 = t96;
                                                                                    }
                                                                                    void * t97 = (void *)((uint8_t *)&F.l14);
                                                                                    gm_tl874t2atnlh3 t98 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 20));
                                                                                    gm_b16_8 t99;
                                                                                    GM_ST(void *, (uint8_t *)&t99, (void *)(gm_sgjkgsqdq34nu));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(36));
                                                                                    gm_b0_1 t100 = gm_f_add_label_50fj7vv_sso7d0d((void *)NULL, cx, NULL, t97, t98, t99);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    {
                                                                                        void * t101 = gm_l0;
                                                                                        gm_b0_1 t102 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t101, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l14)));
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                    }
                                                                                    goto gm_lb19;
                                                                                }
gm_lb20:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 340, 17);
                                                                            }
gm_lb19:;
                                                                        }
gm_lb18:;
                                                                        uint64_t t103 = gm_l12;
                                                                        uint64_t t104 = (uint64_t)((uint64_t)t103 + (uint64_t)((uint64_t)1ULL));
                                                                        gm_l12 = t104;
                                                                    }
                                                                }
gm_lb16:;
                                                                goto gm_lb14;
                                                            }
gm_lb15:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 339, 13);
                                                        }
gm_lb14:;
                                                    }
gm_lb13:;
                                                    uint64_t t105 = gm_l9;
                                                    uint64_t t106 = (uint64_t)((uint64_t)t105 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l9 = t106;
                                                }
                                            }
gm_lb11:;
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 338, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t107 = gm_l6;
                                uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
                                gm_l6 = t108;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 337, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t109 = gm_l3;
            uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t110;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_handler_clauses_n3lq2s1(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_handler_clauses_n3lq2s1 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* taken */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 258u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t7) + 776));
    gm_l1 = t8;
    void * t9 = gm_l0;
    gm_trqfvmjtt4sij t10;
    gm_f_list_4kh12ib((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t9) + 776), t10);
    gm_b16_8 t11 = gm_l1;
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t17 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t15) + (uintptr_t)t17 * 72), 72);
                        void * t18 = gm_l0;
                        void * t19 = GM_LD(void *, ((uint8_t *)t18));
                        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 200));
                        uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 200) + 8));
                        uint64_t t22 = GM_LD(uint64_t, ((uint8_t *)&F.l4));
                        if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcgr2mvgis129a, 275, 12);
                        uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t20) + (uintptr_t)t22 * 184) + 112));
                        if (t23) {
                            void * t24 = gm_l0;
                            void * t25 = (void *)(((uint8_t *)t24) + 776);
                            gm_b0_1 t26 = gm_f_push_qkkb0em((void *)NULL, cx, NULL, t25, &(*(gm_t0aj6h9h7p3om *)((uint8_t *)&F.l4)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t27 = gm_l0;
                            gm_b0_1 t28 = gm_f_check_clause_1b0dqf0((void *)NULL, cx, NULL, t27, &(*(gm_t0aj6h9h7p3om *)((uint8_t *)&F.l4)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 272, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l3;
            uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t30;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_handler_clauses_n3lq2s1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_handler_clauses_n3lq2s1 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* taken */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 258u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t7) + 776));
    gm_l1 = t8;
    void * t9 = gm_l0;
    gm_trqfvmjtt4sij t10;
    gm_f_list_4kh12ib_sso7d0d((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t9) + 776), t10);
    gm_b16_8 t11 = gm_l1;
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t17 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t15) + (uintptr_t)t17 * 72), 72);
                        void * t18 = gm_l0;
                        void * t19 = GM_LD(void *, ((uint8_t *)t18));
                        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 200));
                        uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 200) + 8));
                        uint64_t t22 = GM_LD(uint64_t, ((uint8_t *)&F.l4));
                        if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcgr2mvgis129a, 275, 12);
                        uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t20) + (uintptr_t)t22 * 184) + 112));
                        if (t23) {
                            void * t24 = gm_l0;
                            void * t25 = (void *)(((uint8_t *)t24) + 776);
                            gm_b0_1 t26 = gm_f_push_qkkb0em_sso7d0d((void *)NULL, cx, NULL, t25, &(*(gm_t0aj6h9h7p3om *)((uint8_t *)&F.l4)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t27 = gm_l0;
                            gm_b0_1 t28 = gm_f_check_clause_1b0dqf0_sso7d0d((void *)NULL, cx, NULL, t27, &(*(gm_t0aj6h9h7p3om *)((uint8_t *)&F.l4)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 272, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l3;
            uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t30;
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
inline __attribute__((aligned(4))) uint8_t gm_f_check_pending_clause_33df87a(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_check_pending_clause_33df87a F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK(&F, 424u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tjlipo8tm3385 gm_l6;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t7) + 776));
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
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
                {
                    uint64_t t13 = gm_l3;
                    void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t16 = gm_l3;
                    gm_t0aj6h9h7p3om t17 = GM_LD(gm_t0aj6h9h7p3om, (((uint8_t *)t14) + (uintptr_t)t16 * 72));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l6 + 0), t13);
                    GM_ST(gm_t0aj6h9h7p3om, ((uint8_t *)&gm_l6 + 8), t17);
                }
                {
                    {
                        uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t18;
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l6) + 8), 72);
                        }
                        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 40));
                        uint32_t t20 = gm_l1;
                        uint8_t t21 = (!(t19 == t20));
                        if (t21) {
                            goto gm_lb3;
                        }
                        {
                            void * t22 = gm_l0;
                            void * t23 = gm_l0;
                            void * t24 = (void *)(((uint8_t *)t23) + 776);
                            uint64_t t25 = gm_l4;
                            gm_t0aj6h9h7p3om t26;
                            gm_f_remove_76216q8((void *)&t26, t24, t25);
                            gm_b0_1 t27 = gm_f_check_clause_1b0dqf0((void *)NULL, cx, NULL, t22, &t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        F.ret = ((uint8_t)1);
                        goto gm_fret;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 286, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l3;
            uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t29;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_check_pending_clause_33df87a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_check_pending_clause_33df87a F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK(&F, 424u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tjlipo8tm3385 gm_l6;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t7) + 776));
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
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
                {
                    uint64_t t13 = gm_l3;
                    void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t16 = gm_l3;
                    gm_t0aj6h9h7p3om t17 = GM_LD(gm_t0aj6h9h7p3om, (((uint8_t *)t14) + (uintptr_t)t16 * 72));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l6 + 0), t13);
                    GM_ST(gm_t0aj6h9h7p3om, ((uint8_t *)&gm_l6 + 8), t17);
                }
                {
                    {
                        uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t18;
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l6) + 8), 72);
                        }
                        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 40));
                        uint32_t t20 = gm_l1;
                        uint8_t t21 = (!(t19 == t20));
                        if (t21) {
                            goto gm_lb3;
                        }
                        {
                            void * t22 = gm_l0;
                            void * t23 = gm_l0;
                            void * t24 = (void *)(((uint8_t *)t23) + 776);
                            uint64_t t25 = gm_l4;
                            gm_t0aj6h9h7p3om t26;
                            gm_f_remove_76216q8((void *)&t26, t24, t25);
                            gm_b0_1 t27 = gm_f_check_clause_1b0dqf0_sso7d0d((void *)NULL, cx, NULL, t22, &t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        F.ret = ((uint8_t)1);
                        goto gm_fret;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 286, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l3;
            uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t29;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_clause_may_break_iuou7ii(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clause_may_break_iuou7ii F;
    void * gm_l0; /* s */
    void * gm_l1; /* c */
    gm_b16_8 gm_l2; /* text */
    uint64_t gm_l3; /* i */
    uint8_t gm_l4; /* before */
    uint8_t gm_l5; /* after */
    GM_STACK_CHECK_SHALLOW(&F, 440u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l6;
    uint8_t gm_l7;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    void * t10 = gm_l1;
    void * t11 = GM_LD(void *, (((uint8_t *)t10) + 48));
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)t11) + 80));
    void * t13 = gm_f_file_o15fqku(t9, t12);
    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 16));
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 16) + 8));
    void * t16 = gm_l1;
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 48));
    uint32_t t18 = GM_LD(uint32_t, ((((uint8_t *)t17) + 80) + 4));
    void * t19 = gm_l1;
    void * t20 = GM_LD(void *, (((uint8_t *)t19) + 48));
    uint32_t t21 = GM_LD(uint32_t, ((((uint8_t *)t20) + 80) + 8));
    uint64_t t22 = (uintptr_t)t18;
    uint64_t t23 = (uintptr_t)t21;
    if (t22 > t23 || t23 > (uintptr_t)t15) gm_trap_slice(t22, t23, t15, gm_srcgr2mvgis129a, 143, 13);
    uint64_t t24 = ((uintptr_t)t21) - (uintptr_t)t18;
    gm_b16_8 t25;
    GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t14 + (uintptr_t)t18 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
    gm_l2 = t25;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t26 = gm_l3;
            uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)5ULL), &r27);
            if (o28) gm_trap("integer overflow in `+`", gm_srcgr2mvgis129a, 145, 11);
            uint64_t t29 = r27;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t31 = (t29 <= t30);
            if (!t31) {
                goto gm_lb1;
            }
            {
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t34 = gm_l3;
                uint64_t t35 = gm_l3;
                uint64_t r36; bool o37 = __builtin_add_overflow(t35, ((uint64_t)5ULL), &r36);
                if (o37) gm_trap("integer overflow in `+`", gm_srcgr2mvgis129a, 146, 20);
                uint64_t t38 = r36;
                uint64_t t39 = (uintptr_t)t34;
                uint64_t t40 = (uintptr_t)t38;
                if (t39 > t40 || t40 > (uintptr_t)t33) gm_trap_slice(t39, t40, t33, gm_srcgr2mvgis129a, 146, 12);
                uint64_t t41 = ((uintptr_t)t38) - (uintptr_t)t34;
                gm_b16_8 t42;
                GM_ST(void *, (uint8_t *)&t42, (void *)(((uint8_t *)t32 + (uintptr_t)t34 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(t41));
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s8av3ru5o85v4));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(5));
                uint8_t t44 = (gm_eq0iqiubfm7e(((uint8_t *)&t42), ((uint8_t *)&t43)));
                if (t44) {
                    uint64_t t45 = gm_l3;
                    uint8_t t46 = ((t45 == ((uint64_t)0ULL)));
                    if (t46) {
                        gm_l6 = ((uint8_t)1);
                    } else {
                        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t49 = gm_l3;
                        uint64_t x52 = t49;
                        uint64_t r50 = (uint64_t)(x52 - ((uint64_t)1ULL)); bool o51 = r50 > x52;
                        if (o51) gm_trap("integer overflow in `-`", gm_srcgr2mvgis129a, 147, 55);
                        uint64_t t53 = r50;
                        if ((uintptr_t)t53 >= (uintptr_t)(t48)) gm_trap_index((uintptr_t)t53, t48, gm_srcgr2mvgis129a, 147, 50);
                        uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)t47) + (uintptr_t)t53 * 1));
                        uint8_t t55 = gm_f_is_word_byte_q4au58k(t54);
                        uint8_t t56 = (uint8_t)!t55;
                        gm_l6 = t56;
                    }
                    uint8_t t57 = gm_l6;
                    gm_l4 = t57;
                    uint64_t t58 = gm_l3;
                    uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)5ULL), &r59);
                    if (o60) gm_trap("integer overflow in `+`", gm_srcgr2mvgis129a, 148, 22);
                    uint64_t t61 = r59;
                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint8_t t63 = ((t61 == t62));
                    if (t63) {
                        gm_l7 = ((uint8_t)1);
                    } else {
                        void * t64 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t66 = gm_l3;
                        uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)5ULL), &r67);
                        if (o68) gm_trap("integer overflow in `+`", gm_srcgr2mvgis129a, 148, 65);
                        uint64_t t69 = r67;
                        if ((uintptr_t)t69 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t69, t65, gm_srcgr2mvgis129a, 148, 60);
                        uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)t64) + (uintptr_t)t69 * 1));
                        uint8_t t71 = gm_f_is_word_byte_q4au58k(t70);
                        uint8_t t72 = (uint8_t)!t71;
                        gm_l7 = t72;
                    }
                    uint8_t t73 = gm_l7;
                    gm_l5 = t73;
                    {
                        {
                            uint8_t t74 = gm_l4;
                            if (!t74) {
                                goto gm_lb5;
                            }
                            uint8_t t75 = gm_l5;
                            if (!t75) {
                                goto gm_lb5;
                            }
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
gm_lb5:;
                    }
gm_lb4:;
                }
                uint64_t t76 = gm_l3;
                uint64_t r77; bool o78 = __builtin_add_overflow(t76, ((uint64_t)1ULL), &r77);
                if (o78) gm_trap("integer overflow in `+`", gm_srcgr2mvgis129a, 151, 9);
                uint64_t t79 = r77;
                gm_l3 = t79;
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_decl_clause_0i5kmeb(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_decl_clause_0i5kmeb F;
    void * gm_l0; /* h */
    gm_b16_8 gm_l1; /* name */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 242u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = ((uint64_t)0ULL);
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 64) + 8));
    gm_l2 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l3;
                        gm_l4 = t12;
                        void * t13 = gm_l0;
                        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 64));
                        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 64) + 8));
                        uint64_t t16 = gm_l4;
                        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcgr2mvgis129a, 263, 12);
                        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t14) + (uintptr_t)t16 * 72));
                        gm_b16_8 t18 = gm_l1;
                        uint8_t t19 = (gm_eq0iqiubfm7e(((uint8_t *)&t17), ((uint8_t *)&t18)));
                        if (t19) {
                            uint64_t t20 = gm_l4;
                            gm_tf5srh4mp4b3i t21;
                            GM_ST(uint8_t, (uint8_t *)&t21 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t21 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t21 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t21), t20);
                            ((uint8_t *)&t21)[8] = 1;
                            F.ret = t21;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 262, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t22 = gm_l3;
            uint64_t t23 = (uint64_t)((uint64_t)t22 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t23;
        }
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t24;
    memset(&t24, 0, sizeof t24);
    F.ret = t24;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_handler_gd3gpcg(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_declare_handler_gd3gpcg F;
    uint64_t gm_l1; /* module */
    void * gm_l2; /* h */
    gm_b16_8 gm_l4; /* ps */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_tnnjeerolos0a gm_l8; /* kind */
    gm_t88rcucg1b7uk gm_l9; /* ty */
    void * gm_l10; /* t */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_t08olq97rscn3 gm_l13; /* n */
    uint32_t gm_l14; /* pid */
    gm_t66j1im9ip128 gm_l15; /* saved */
    gm_tqu3m2l3n8mnc gm_l16; /* r */
    gm_t88rcucg1b7uk gm_l17; /* for_ty */
    gm_tnpifv20irnph gm_l18; /* effects */
    gm_b16_8 gm_l19; /* list_ */
    gm_tiilmfd16v3fc gm_l20; /* eref */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint32_t gm_l25; /* g */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint32_t gm_l30; /* g */
    uint8_t gm_l32; /* duplicate */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* k */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint8_t gm_l46; /* all */
    gm_b16_8 gm_l47; /* <tmp> */
    uint64_t gm_l48; /* <tmp> */
    uint64_t gm_l49; /* i */
    gm_b16_8 gm_l51; /* <tmp> */
    uint64_t gm_l52; /* <tmp> */
    uint8_t gm_l54; /* known */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    uint8_t gm_l59; /* exits */
    gm_b16_8 gm_l60; /* <tmp> */
    uint64_t gm_l61; /* <tmp> */
    gm_tf5srh4mp4b3i gm_l63; /* found */
    uint64_t gm_l64; /* ci */
    gm_tep2drsl9408b gm_l65; /* sig */
    uint64_t gm_l67; /* ci */
    gm_tl874t2atnlh3 gm_l68; /* at */
    uint32_t gm_l69; /* fn_id */
    uint64_t gm_l70; /* ci */
    void * gm_l71; /* d */
    GM_STACK_CHECK(&F, 4601u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l72;
    uint8_t gm_l73;
    gm_tdr8bh2bm3fc8 gm_l74;
    uint8_t gm_l75;
    uint8_t gm_l76;
    {
        gm_trqfvmjtt4sij t93;
        gm_f_list_af74s0q((void *)&t93, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t93;
        {
            {
                void * t94 = gm_l2;
                uint8_t t95 = (uint8_t)((((uint8_t *)t94))[16] != 0);
                if (!t95) {
                    goto gm_lb2;
                }
                gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)t94));
                gm_l4 = t96;
                gm_b16_8 t97 = gm_l4;
                gm_l5 = t97;
                gm_l6 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t99 = gm_l6;
                        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint8_t t101 = (t99 < t100);
                        if (!t101) {
                            goto gm_lb3;
                        }
                        {
                            void * t102 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint64_t t104 = gm_l6;
                            {
                                {
                                    memmove(((uint8_t *)&F.l7), (((uint8_t *)t102) + (uintptr_t)t104 * 56), 56);
                                    gm_tnnjeerolos0a t105;
                                    GM_ST(uint8_t, (uint8_t *)&t105 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t105 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t105 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)0ULL));
                                    gm_l8 = t105;
                                    void * t106 = F.l0;
                                    void * t107 = (void *)(((uint8_t *)t106) + 8);
                                    gm_t88rcucg1b7uk t108 = gm_f_type_ty_9ph2gbr((void *)NULL, cx, NULL, t107);
                                    if (gm_unw.kind) {
                                        goto gm_ll98;
                                    }
                                    gm_l9 = t108;
                                    {
                                        {
                                            uint8_t t109 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l7) + 24)) != 0);
                                            if (!t109) {
                                                goto gm_lb9;
                                            }
                                            void * t110 = GM_LD(void *, (((uint8_t *)&F.l7) + 24));
                                            gm_l10 = t110;
                                            void * t111 = gm_l10;
                                            uint8_t t112 = gm_f_is_effects_kind_uutbf9u(t111);
                                            if (t112) {
                                                gm_tnnjeerolos0a t113;
                                                GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t113 + 4, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)1ULL));
                                                gm_l8 = t113;
                                            } else {
                                                void * t114 = gm_l10;
                                                {
                                                    {
                                                        uint8_t t115 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                                                        uint8_t t116 = (uint8_t)(t115 == ((uint8_t)6ULL));
                                                        if (!t116) {
                                                            goto gm_lb11;
                                                        }
                                                        gm_l73 = ((uint8_t)1);
                                                        goto gm_lb10;
                                                    }
gm_lb11:;
                                                    {
                                                        gm_l73 = ((uint8_t)0);
                                                        goto gm_lb10;
                                                    }
gm_lb12:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 28, 32);
                                                }
gm_lb10:;
                                                uint8_t t117 = gm_l73;
                                                if (t117) {
                                                    void * t118 = gm_l10;
                                                    gm_b16_8 t119;
                                                    GM_ST(void *, (uint8_t *)&t119, (void *)(gm_s2737i1iq57nf));
                                                    GM_ST(uintptr_t, (uint8_t *)&t119 + 8, (uintptr_t)(4));
                                                    uint8_t t120 = gm_f_ident_is_uo88ron(t118, t119);
                                                    gm_l72 = t120;
                                                } else {
                                                    gm_l72 = ((uint8_t)0);
                                                }
                                                uint8_t t121 = gm_l72;
                                                uint8_t t122 = (uint8_t)!t121;
                                                if (t122) {
                                                    void * t123 = F.l0;
                                                    uint64_t t124 = gm_l1;
                                                    void * t125 = gm_l10;
                                                    gm_t88rcucg1b7uk t126 = gm_f_resolve_type_jjodbei((void *)NULL, cx, NULL, t123, t124, t125);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll98;
                                                    }
                                                    gm_l9 = t126;
                                                    gm_t88rcucg1b7uk t127 = gm_l9;
                                                    gm_tnnjeerolos0a t128;
                                                    GM_ST(uint8_t, (uint8_t *)&t128 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t128 + 2, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)2ULL));
                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t128 + 4), t127);
                                                    gm_l8 = t128;
                                                }
                                            }
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                        void * t129 = F.l0;
                                        gm_tl874t2atnlh3 t130 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l7) + 40));
                                        gm_b16_8 t131;
                                        GM_ST(void *, (uint8_t *)&t131, (void *)(gm_shqja2jbdo2o0));
                                        GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(57));
                                        gm_b0_1 t132 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t129, t130, t131);
                                        if (gm_unw.kind) {
                                            goto gm_ll98;
                                        }
                                        goto gm_lb5;
                                    }
gm_lb8:;
                                    gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                    gm_l11 = t133;
                                    gm_l12 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t135 = gm_l12;
                                            uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                            uint8_t t137 = (t135 < t136);
                                            if (!t137) {
                                                goto gm_lb13;
                                            }
                                            {
                                                void * t138 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                                uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                uint64_t t140 = gm_l12;
                                                {
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&gm_l13), (((uint8_t *)t138) + (uintptr_t)t140 * 32), 32);
                                                        }
                                                        void * t141 = F.l0;
                                                        gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                                        gm_tnnjeerolos0a t143 = gm_l8;
                                                        uint32_t t144 = gm_f_new_param_7010dt4((void *)NULL, cx, NULL, t141, t142, t143);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll134;
                                                        }
                                                        gm_l14 = t144;
                                                        {
                                                            void * t145 = (void *)((uint8_t *)&F.l3);
                                                            gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                                            gm_t88rcucg1b7uk t147 = gm_l9;
                                                            void * t148 = gm_l2;
                                                            gm_tl874t2atnlh3 t149 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t148) + 80));
                                                            uint32_t t150 = gm_l14;
                                                            gm_t9805qtonbsag t151;
                                                            GM_ST(uint8_t, (uint8_t *)&t151 + 5, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t151 + 6, 0);
                                                            GM_ST(uint32_t, ((uint8_t *)&t151), t150);
                                                            ((uint8_t *)&t151)[4] = 1;
                                                            gm_t5v0c8ia6a5mo t152;
                                                            GM_ST(uint8_t, (uint8_t *)&t152 + 49, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t152 + 50, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t152 + 52, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t152 + 0), t146);
                                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t152 + 16), t147);
                                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t152 + 20), t149);
                                                            GM_ST(void *, ((uint8_t *)&t152 + 32), ((void *)0));
                                                            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t152 + 40), t151);
                                                            GM_ST(uint8_t, ((uint8_t *)&t152 + 48), ((uint8_t)0));
                                                            gm_b0_1 t153 = gm_f_push_o8u01sh((void *)NULL, cx, NULL, t145, &t152);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll134;
                                                            }
                                                        }
                                                        goto gm_lb16;
                                                    }
gm_lb17:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 36, 13);
                                                }
gm_lb16:;
                                            }
gm_lb15:;
                                            uint64_t t154 = gm_l12;
                                            uint64_t t155 = (uint64_t)((uint64_t)t154 + (uint64_t)((uint64_t)1ULL));
                                            gm_l12 = t155;
                                        }
                                    }
                                    goto gm_ls156;
gm_ll134:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb13; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb15; }
                                    }
                                    goto gm_ll98;
gm_ls156:;
gm_lb13:;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 22, 9);
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint64_t t157 = gm_l6;
                        uint64_t t158 = (uint64_t)((uint64_t)t157 + (uint64_t)((uint64_t)1ULL));
                        gm_l6 = t158;
                    }
                }
                goto gm_ls159;
gm_ll98:;
                if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb3; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb5; }
                }
                goto gm_lad;
gm_ls159:;
gm_lb3:;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        void * t160 = F.l0;
        gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&t161));
        gm_f_scope_type_params_2di4dm5((void *)&gm_l15, (void *)NULL, cx, NULL, t160, t162);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t163 = F.l0;
        uint64_t t164 = gm_l1;
        void * t165 = gm_l2;
        void * t166 = GM_LD(void *, (((uint8_t *)t165) + 24));
        gm_f_resolve_effect_ref_bggirs2((void *)&gm_l16, (void *)NULL, cx, NULL, t163, t164, t166);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t167 = F.l0;
        uint64_t t168 = gm_l1;
        void * t169 = gm_l2;
        void * t170 = GM_LD(void *, (((uint8_t *)t169) + 32));
        gm_t88rcucg1b7uk t171 = gm_f_resolve_type_jjodbei((void *)NULL, cx, NULL, t167, t168, t170);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t171;
        gm_tnpifv20irnph t172 = gm_f_empty_effects_r0iv3pv();
        gm_l18 = t172;
        {
            {
                void * t173 = gm_l2;
                uint8_t t174 = (uint8_t)(((((uint8_t *)t173) + 40))[16] != 0);
                if (!t174) {
                    goto gm_lb19;
                }
                gm_b16_8 t175 = GM_LD(gm_b16_8, (((uint8_t *)t173) + 40));
                gm_l19 = t175;
                void * t176 = F.l0;
                uint64_t t177 = gm_l1;
                gm_b16_8 t178 = gm_l19;
                gm_b16_8 t179 = GM_LD(gm_b16_8, ((uint8_t *)&t178));
                gm_tnpifv20irnph t180 = gm_f_resolve_effect_list_uhjlh6o((void *)NULL, cx, NULL, t176, t177, t179);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l18 = t180;
                goto gm_lb18;
            }
gm_lb19:;
        }
gm_lb18:;
        void * t181 = F.l0;
        gm_f_unscope_type_params_bofhhep(t181, &(*(gm_t66j1im9ip128 *)((uint8_t *)&gm_l15)));
        uint8_t t182 = (uint8_t)((((uint8_t *)&gm_l16))[24] != 0);
        if (t182) {
            memmove(((uint8_t *)&gm_l20), ((uint8_t *)&gm_l16), 24);
        } else {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t183 = F.l0;
        void * t184 = (void *)(((uint8_t *)t183) + 8);
        gm_t88rcucg1b7uk t185 = gm_l17;
        uint8_t t186 = gm_f_is_error_8k27gd1(t184, GM_CONV(gm_csguankko4lmhd, t185));
        if (t186) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        gm_trqfvmjtt4sij t187;
        gm_f_list_go2qg0b((void *)&t187, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l21 = t187;
        gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_l22 = t188;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t190 = gm_l23;
                uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                uint8_t t192 = (t190 < t191);
                if (!t192) {
                    goto gm_lb20;
                }
                {
                    void * t193 = GM_LD(void *, ((uint8_t *)&gm_l22));
                    uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint64_t t195 = gm_l23;
                    {
                        {
                            memmove(((uint8_t *)&F.l24), (((uint8_t *)t193) + (uintptr_t)t195 * 56), 56);
                            {
                                {
                                    uint8_t t196 = (uint8_t)(((((uint8_t *)&F.l24) + 40))[4] != 0);
                                    if (!t196) {
                                        goto gm_lb26;
                                    }
                                    uint32_t t197 = GM_LD(uint32_t, (((uint8_t *)&F.l24) + 40));
                                    gm_l25 = t197;
                                    void * t198 = (void *)((uint8_t *)&F.l21);
                                    uint32_t t199 = gm_l25;
                                    gm_b0_1 t200 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t198, t199);
                                    if (gm_unw.kind) {
                                        goto gm_ll189;
                                    }
                                    goto gm_lb25;
                                }
gm_lb26:;
                            }
gm_lb25:;
                            goto gm_lb23;
                        }
gm_lb24:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 51, 5);
                    }
gm_lb23:;
                }
gm_lb22:;
                uint64_t t201 = gm_l23;
                uint64_t t202 = (uint64_t)((uint64_t)t201 + (uint64_t)((uint64_t)1ULL));
                gm_l23 = t202;
            }
        }
        goto gm_ls203;
gm_ll189:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb20; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb22; }
        }
        goto gm_lad;
gm_ls203:;
gm_lb20:;
    }
    {
        uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&F.l21) + 8));
        uint8_t t205 = (t204 > ((uint64_t)0ULL));
        if (t205) {
            gm_trqfvmjtt4sij t206;
            gm_f_list_go2qg0b((void *)&t206, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l26 = t206;
            void * t207 = F.l0;
            gm_t88rcucg1b7uk t208 = gm_l17;
            gm_closure t209 = ((gm_closure){(void *)gm_f_fn_ghsfpgh, (void *)&F.h, cx});
            gm_f_walk_v858co7(t207, GM_CONV(gm_csguankko4lmhd, t208), t209);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t210 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            gm_l27 = t210;
            gm_l28 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t212 = gm_l28;
                    uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                    uint8_t t214 = (t212 < t213);
                    if (!t214) {
                        goto gm_lb27;
                    }
                    {
                        void * t215 = GM_LD(void *, ((uint8_t *)&gm_l27));
                        uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                        uint64_t t217 = gm_l28;
                        {
                            {
                                memmove(((uint8_t *)&F.l29), (((uint8_t *)t215) + (uintptr_t)t217 * 56), 56);
                                uint8_t t218 = (uint8_t)(((((uint8_t *)&F.l29) + 40))[4] != 0);
                                if (t218) {
                                    uint32_t t219 = GM_LD(uint32_t, (((uint8_t *)&F.l29) + 40));
                                    gm_l30 = t219;
                                } else {
                                    goto gm_lb29;
                                }
                                uint32_t t220 = gm_l30;
                                gm_b16_8 t221 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                uint8_t t222 = 0;
                                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t221) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t221))) + i * 4, ((uint8_t *)&t220))) { t222 = 1; break; }
                                uint8_t t223 = (uint8_t)(!t222);
                                if (t223) {
                                    void * t224 = F.l0;
                                    void * t225 = gm_l2;
                                    gm_tl874t2atnlh3 t226 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t225) + 80));
                                    gm_b16_8 t227 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                                    gm_tnpifv20irnph t228;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t228 + 0), t227);
                                    gm_b16_8 t229 = gm_f_format_mgpfvh0((void *)NULL, cx, NULL, t228);
                                    if (gm_unw.kind) {
                                        goto gm_ll211;
                                    }
                                    gm_b16_8 t230 = GM_LD(gm_b16_8, ((uint8_t *)&t229));
                                    gm_b0_1 t231 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t224, t226, t230);
                                    if (gm_unw.kind) {
                                        goto gm_ll211;
                                    }
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
                                goto gm_lb30;
                            }
gm_lb31:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 59, 9);
                        }
gm_lb30:;
                    }
gm_lb29:;
                    uint64_t t232 = gm_l28;
                    uint64_t t233 = (uint64_t)((uint64_t)t232 + (uint64_t)((uint64_t)1ULL));
                    gm_l28 = t233;
                }
            }
            goto gm_ls234;
gm_ll211:;
            if (gm_unw.frame == &F.h && gm_unw.label == 3) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb27; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb29; }
            }
            goto gm_lad;
gm_ls234:;
gm_lb27:;
        }
        void * t235 = F.l0;
        void * t236 = GM_LD(void *, (((uint8_t *)t235) + 1144));
        uint64_t t237 = GM_LD(uint64_t, ((((uint8_t *)t235) + 1144) + 8));
        uint32_t t238 = GM_LD(uint32_t, ((uint8_t *)&gm_l20));
        if ((uintptr_t)t238 >= (uintptr_t)(t237)) gm_trap_index((uintptr_t)t238, t237, gm_srcgr2mvgis129a, 67, 13);
        memmove(((uint8_t *)&F.l31), (((uint8_t *)t236) + (uintptr_t)t238 * 56), 56);
        gm_l32 = ((uint8_t)0);
        uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l21) + 8));
        uint8_t t240 = ((t239 == ((uint64_t)0ULL)));
        if (t240) {
            void * t241 = F.l0;
            gm_b16_8 t242 = GM_LD(gm_b16_8, (((uint8_t *)t241) + 640));
            gm_l33 = t242;
            gm_l34 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t244 = gm_l34;
                    uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                    uint8_t t246 = (t244 < t245);
                    if (!t246) {
                        goto gm_lb32;
                    }
                    {
                        void * t247 = GM_LD(void *, ((uint8_t *)&gm_l33));
                        uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                        uint64_t t249 = gm_l34;
                        {
                            {
                                memmove(((uint8_t *)&F.l35), (((uint8_t *)t247) + (uintptr_t)t249 * 72), 72);
                                {
                                    {
                                        void * t250 = (void *)((uint8_t *)&F.l35);
                                        void * t251 = (void *)((uint8_t *)&gm_l20);
                                        int32_t t252 = gm_f_cmp_ref_8ntrqll(t250, t251);
                                        uint8_t t253 = ((t252 == ((int32_t)0LL)));
                                        if (!t253) {
                                            goto gm_lb38;
                                        }
                                        gm_t88rcucg1b7uk t254 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l35) + 24));
                                        gm_t88rcucg1b7uk t255 = gm_l17;
                                        uint8_t t256 = (gm_eq9m6mvtmgde(((uint8_t *)&t254), ((uint8_t *)&t255)));
                                        if (!t256) {
                                            goto gm_lb38;
                                        }
                                        gm_l32 = ((uint8_t)1);
                                        goto gm_lb37;
                                    }
gm_lb38:;
                                }
gm_lb37:;
                                goto gm_lb35;
                            }
gm_lb36:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 72, 9);
                        }
gm_lb35:;
                    }
gm_lb34:;
                    uint64_t t257 = gm_l34;
                    uint64_t t258 = (uint64_t)((uint64_t)t257 + (uint64_t)((uint64_t)1ULL));
                    gm_l34 = t258;
                }
            }
gm_lb32:;
            uint8_t t259 = gm_l32;
            uint8_t t260 = (uint8_t)!t259;
            if (t260) {
                gm_l37 = ((uint64_t)0ULL);
                void * t261 = F.l0;
                uint64_t t262 = GM_LD(uint64_t, ((((uint8_t *)t261) + 688) + 8));
                gm_l36 = t262;
                {
                    for (;;) {
                        uint64_t t264 = gm_l37;
                        uint64_t t265 = gm_l36;
                        uint8_t t266 = (t264 < t265);
                        if (!t266) {
                            goto gm_lb39;
                        }
                        {
                            {
                                {
                                    uint64_t t267 = gm_l37;
                                    gm_l38 = t267;
                                    void * t268 = F.l0;
                                    uint64_t t269 = gm_l38;
                                    void * t270 = (void *)((uint8_t *)&gm_l20);
                                    gm_t88rcucg1b7uk t271 = gm_l17;
                                    uint8_t t272 = gm_f_template_instance_is_ovv1pcj((void *)NULL, cx, NULL, t268, t269, t270, t271);
                                    if (gm_unw.kind) {
                                        goto gm_ll263;
                                    }
                                    if (t272) {
                                        gm_l32 = ((uint8_t)1);
                                    }
                                    goto gm_lb42;
                                }
gm_lb43:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 76, 13);
                            }
gm_lb42:;
                        }
gm_lb41:;
                        uint64_t t273 = gm_l37;
                        uint64_t t274 = (uint64_t)((uint64_t)t273 + (uint64_t)((uint64_t)1ULL));
                        gm_l37 = t274;
                    }
                }
                goto gm_ls275;
gm_ll263:;
                if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb39; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb41; }
                }
                goto gm_lad;
gm_ls275:;
gm_lb39:;
            }
        } else {
            {
                gm_b16_8 t276 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                gm_t88rcucg1b7uk t277 = gm_l17;
                gm_tnpifv20irnph t278 = gm_l18;
                gm_tiilmfd16v3fc t279 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l20));
                gm_b16_8 t280 = gm_f_empty_slice_d914i5u();
                void * t281 = gm_l2;
                gm_tl874t2atnlh3 t282 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t281) + 80));
                gm_tcma96a9cuhj7 t283;
                GM_ST(uint32_t, (uint8_t *)&t283 + 44, 0);
                GM_ST(uint8_t, (uint8_t *)&t283 + 81, 0);
                GM_ST(uint16_t, (uint8_t *)&t283 + 82, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t283 + 0), t276);
                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t283 + 16), t279);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t283 + 40), t277);
                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t283 + 48), t278);
                GM_ST(gm_b16_8, ((uint8_t *)&t283 + 64), t280);
                GM_ST(uint8_t, ((uint8_t *)&t283 + 80), ((uint8_t)1));
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t283 + 84), t282);
                F.l39 = t283;
            }
            void * t284 = F.l0;
            gm_b16_8 t285 = GM_LD(gm_b16_8, (((uint8_t *)t284) + 640));
            gm_l40 = t285;
            gm_l41 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t287 = gm_l41;
                    uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                    uint8_t t289 = (t287 < t288);
                    if (!t289) {
                        goto gm_lb44;
                    }
                    {
                        void * t290 = GM_LD(void *, ((uint8_t *)&gm_l40));
                        uint64_t t291 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                        uint64_t t292 = gm_l41;
                        {
                            {
                                memmove(((uint8_t *)&F.l42), (((uint8_t *)t290) + (uintptr_t)t292 * 72), 72);
                                void * t293 = F.l0;
                                void * t294 = (void *)((uint8_t *)&F.l39);
                                void * t295 = (void *)((uint8_t *)&F.l42);
                                gm_t88rcucg1b7uk t296 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l42) + 24));
                                uint8_t t297 = gm_f_template_probe_is_d1ep4c6((void *)NULL, cx, NULL, t293, t294, t295, t296);
                                if (gm_unw.kind) {
                                    goto gm_ll286;
                                }
                                if (t297) {
                                    gm_l32 = ((uint8_t)1);
                                }
                                goto gm_lb47;
                            }
gm_lb48:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 82, 9);
                        }
gm_lb47:;
                    }
gm_lb46:;
                    uint64_t t298 = gm_l41;
                    uint64_t t299 = (uint64_t)((uint64_t)t298 + (uint64_t)((uint64_t)1ULL));
                    gm_l41 = t299;
                }
            }
            goto gm_ls300;
gm_ll286:;
            if (gm_unw.frame == &F.h && gm_unw.label == 6) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb44; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb46; }
            }
            goto gm_lad;
gm_ls300:;
gm_lb44:;
            void * t301 = F.l0;
            gm_b16_8 t302 = GM_LD(gm_b16_8, (((uint8_t *)t301) + 688));
            gm_l43 = t302;
            gm_l44 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t304 = gm_l44;
                    uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                    uint8_t t306 = (t304 < t305);
                    if (!t306) {
                        goto gm_lb49;
                    }
                    {
                        void * t307 = GM_LD(void *, ((uint8_t *)&gm_l43));
                        uint64_t t308 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                        uint64_t t309 = gm_l44;
                        {
                            {
                                memmove(((uint8_t *)&F.l45), (((uint8_t *)t307) + (uintptr_t)t309 * 96), 96);
                                {
                                    {
                                        uint32_t t310 = GM_LD(uint32_t, (((uint8_t *)&F.l45) + 16));
                                        uint32_t t311 = GM_LD(uint32_t, ((uint8_t *)&gm_l20));
                                        uint8_t t312 = ((t310 == t311));
                                        if (!t312) {
                                            goto gm_lb55;
                                        }
                                        void * t313 = F.l0;
                                        gm_t88rcucg1b7uk t314 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l45) + 40));
                                        gm_t88rcucg1b7uk t315 = gm_l17;
                                        uint8_t t316 = gm_f_may_unify_0noeh56(t313, GM_CONV(gm_csguankko4lmhd, t314), GM_CONV(gm_csguankko4lmhd, t315));
                                        if (!t316) {
                                            goto gm_lb55;
                                        }
                                        uint64_t t317 = GM_LD(uint64_t, (((((uint8_t *)&F.l45) + 16) + 8) + 8));
                                        uint64_t t318 = GM_LD(uint64_t, ((((uint8_t *)&gm_l20) + 8) + 8));
                                        uint8_t t319 = ((t317 == t318));
                                        if (!t319) {
                                            goto gm_lb55;
                                        }
                                        gm_l46 = ((uint8_t)1);
                                        gm_b16_8 t320 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l45) + 16) + 8));
                                        gm_l47 = t320;
                                        gm_l48 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t322 = gm_l48;
                                                uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                                uint8_t t324 = (t322 < t323);
                                                if (!t324) {
                                                    goto gm_lb56;
                                                }
                                                {
                                                    {
                                                        uint64_t t325 = gm_l48;
                                                        void * t326 = GM_LD(void *, ((uint8_t *)&gm_l47));
                                                        uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                                        uint64_t t328 = gm_l48;
                                                        gm_toa2vhe3l4hfr t329 = GM_LD(gm_toa2vhe3l4hfr, (((uint8_t *)t326) + (uintptr_t)t328 * 40));
                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l74 + 0), t325);
                                                        GM_ST(gm_toa2vhe3l4hfr, ((uint8_t *)&gm_l74 + 8), t329);
                                                    }
                                                    {
                                                        {
                                                            uint64_t t330 = GM_LD(uint64_t, ((uint8_t *)&gm_l74));
                                                            gm_l49 = t330;
                                                            {
                                                                memmove(((uint8_t *)&F.l50), (((uint8_t *)&gm_l74) + 8), 40);
                                                            }
                                                            {
                                                                void * t331 = F.l0;
                                                                void * t332 = GM_LD(void *, (((uint8_t *)&gm_l20) + 8));
                                                                uint64_t t333 = GM_LD(uint64_t, ((((uint8_t *)&gm_l20) + 8) + 8));
                                                                uint64_t t334 = gm_l49;
                                                                if ((uintptr_t)t334 >= (uintptr_t)(t333)) gm_trap_index((uintptr_t)t334, t333, gm_srcgr2mvgis129a, 89, 48);
                                                                uint8_t t335 = gm_f_arg_may_unify_qmi580g(t331, &(*(gm_toa2vhe3l4hfr *)((uint8_t *)&F.l50)), &(*(gm_toa2vhe3l4hfr *)(((uint8_t *)t332) + (uintptr_t)t334 * 40)));
                                                                uint8_t t336 = (uint8_t)!t335;
                                                                if (t336) {
                                                                    gm_l46 = ((uint8_t)0);
                                                                }
                                                            }
                                                            goto gm_lb59;
                                                        }
gm_lb60:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 88, 17);
                                                    }
gm_lb59:;
                                                }
gm_lb58:;
                                                uint64_t t337 = gm_l48;
                                                uint64_t t338 = (uint64_t)((uint64_t)t337 + (uint64_t)((uint64_t)1ULL));
                                                gm_l48 = t338;
                                            }
                                        }
gm_lb56:;
                                        uint8_t t339 = gm_l46;
                                        if (t339) {
                                            gm_l32 = ((uint8_t)1);
                                        }
                                        goto gm_lb54;
                                    }
gm_lb55:;
                                }
gm_lb54:;
                                goto gm_lb52;
                            }
gm_lb53:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 85, 9);
                        }
gm_lb52:;
                    }
gm_lb51:;
                    uint64_t t340 = gm_l44;
                    uint64_t t341 = (uint64_t)((uint64_t)t340 + (uint64_t)((uint64_t)1ULL));
                    gm_l44 = t341;
                }
            }
gm_lb49:;
        }
    }
    {
        uint8_t t342 = gm_l32;
        if (t342) {
            void * t343 = F.l0;
            void * t344 = gm_l2;
            gm_tl874t2atnlh3 t345 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t344) + 80));
            gm_b16_8 t346 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
            void * t347 = F.l0;
            gm_t88rcucg1b7uk t348 = gm_l17;
            gm_b16_8 t349 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t347, t348);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t350;
            GM_ST(gm_b16_8, ((uint8_t *)&t350 + 0), t346);
            GM_ST(gm_b16_8, ((uint8_t *)&t350 + 16), t349);
            gm_b16_8 t351 = gm_f_format_8h6eueo((void *)NULL, cx, NULL, &t350);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t352 = GM_LD(gm_b16_8, ((uint8_t *)&t351));
            gm_b0_1 t353 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t343, t345, t352);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t354 = gm_l2;
        gm_b16_8 t355 = GM_LD(gm_b16_8, (((uint8_t *)t354) + 64));
        gm_l51 = t355;
        gm_l52 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t357 = gm_l52;
                uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                uint8_t t359 = (t357 < t358);
                if (!t359) {
                    goto gm_lb61;
                }
                {
                    void * t360 = GM_LD(void *, ((uint8_t *)&gm_l51));
                    uint64_t t361 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                    uint64_t t362 = gm_l52;
                    {
                        {
                            memmove(((uint8_t *)&F.l53), (((uint8_t *)t360) + (uintptr_t)t362 * 72), 72);
                            gm_l54 = ((uint8_t)0);
                            gm_b16_8 t363 = GM_LD(gm_b16_8, (((uint8_t *)&F.l31) + 40));
                            gm_l55 = t363;
                            gm_l56 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t365 = gm_l56;
                                    uint64_t t366 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                    uint8_t t367 = (t365 < t366);
                                    if (!t367) {
                                        goto gm_lb66;
                                    }
                                    {
                                        void * t368 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                        uint64_t t369 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                        uint64_t t370 = gm_l56;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l57), (((uint8_t *)t368) + (uintptr_t)t370 * 56), 56);
                                                gm_b16_8 t371 = GM_LD(gm_b16_8, ((uint8_t *)&F.l57));
                                                gm_b16_8 t372 = GM_LD(gm_b16_8, ((uint8_t *)&F.l53));
                                                uint8_t t373 = (gm_eq0iqiubfm7e(((uint8_t *)&t371), ((uint8_t *)&t372)));
                                                if (t373) {
                                                    gm_l54 = ((uint8_t)1);
                                                }
                                                goto gm_lb69;
                                            }
gm_lb70:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 101, 9);
                                        }
gm_lb69:;
                                    }
gm_lb68:;
                                    uint64_t t374 = gm_l56;
                                    uint64_t t375 = (uint64_t)((uint64_t)t374 + (uint64_t)((uint64_t)1ULL));
                                    gm_l56 = t375;
                                }
                            }
gm_lb66:;
                            uint8_t t376 = gm_l54;
                            uint8_t t377 = (uint8_t)!t376;
                            if (t377) {
                                void * t378 = F.l0;
                                gm_tl874t2atnlh3 t379 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l53) + 16));
                                gm_b16_8 t380 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                                gm_b16_8 t381 = GM_LD(gm_b16_8, ((uint8_t *)&F.l53));
                                gm_t6j6smj7qoctu t382;
                                GM_ST(gm_b16_8, ((uint8_t *)&t382 + 0), t380);
                                GM_ST(gm_b16_8, ((uint8_t *)&t382 + 16), t381);
                                gm_b16_8 t383 = gm_f_format_74vh99o((void *)NULL, cx, NULL, &t382);
                                if (gm_unw.kind) {
                                    goto gm_ll356;
                                }
                                gm_b16_8 t384 = GM_LD(gm_b16_8, ((uint8_t *)&t383));
                                gm_b0_1 t385 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t378, t379, t384);
                                if (gm_unw.kind) {
                                    goto gm_ll356;
                                }
                            }
                            goto gm_lb64;
                        }
gm_lb65:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 99, 5);
                    }
gm_lb64:;
                }
gm_lb63:;
                uint64_t t386 = gm_l52;
                uint64_t t387 = (uint64_t)((uint64_t)t386 + (uint64_t)((uint64_t)1ULL));
                gm_l52 = t387;
            }
        }
        goto gm_ls388;
gm_ll356:;
        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb61; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb63; }
        }
        goto gm_lad;
gm_ls388:;
gm_lb61:;
    }
    {
        gm_trqfvmjtt4sij t389;
        gm_f_list_go2qg0b((void *)&t389, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l58 = t389;
        gm_l59 = ((uint8_t)0);
        gm_b16_8 t390 = GM_LD(gm_b16_8, (((uint8_t *)&F.l31) + 40));
        gm_l60 = t390;
        gm_l61 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t392 = gm_l61;
                uint64_t t393 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                uint8_t t394 = (t392 < t393);
                if (!t394) {
                    goto gm_lb71;
                }
                {
                    void * t395 = GM_LD(void *, ((uint8_t *)&gm_l60));
                    uint64_t t396 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                    uint64_t t397 = gm_l61;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l62), (((uint8_t *)t395) + (uintptr_t)t397 * 56), 56);
                            }
                            void * t398 = gm_l2;
                            gm_b16_8 t399 = GM_LD(gm_b16_8, ((uint8_t *)&F.l62));
                            gm_tf5srh4mp4b3i t400 = gm_f_decl_clause_0i5kmeb(t398, t399);
                            gm_l63 = t400;
                            {
                                {
                                    uint8_t t401 = (uint8_t)((((uint8_t *)&gm_l63))[8] != 0);
                                    if (!t401) {
                                        goto gm_lb77;
                                    }
                                    uint64_t t402 = GM_LD(uint64_t, ((uint8_t *)&gm_l63));
                                    gm_l64 = t402;
                                    gm_t9qkh0rsooc8d t403 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l62) + 16));
                                    uint8_t t404 = GM_LD(uint8_t, (((uint8_t *)&t403) + 0));
                                    uint8_t t405 = (uint8_t)(!(t404 == ((uint8_t)0ULL)));
                                    if (!t405) {
                                        goto gm_lb77;
                                    }
                                    void * t406 = F.l0;
                                    void * t407 = gm_l2;
                                    void * t408 = GM_LD(void *, (((uint8_t *)t407) + 64));
                                    uint64_t t409 = GM_LD(uint64_t, ((((uint8_t *)t407) + 64) + 8));
                                    uint64_t t410 = gm_l64;
                                    if ((uintptr_t)t410 >= (uintptr_t)(t409)) gm_trap_index((uintptr_t)t410, t409, gm_srcgr2mvgis129a, 110, 71);
                                    void * t411 = (void *)(((uint8_t *)t408) + (uintptr_t)t410 * 72);
                                    gm_t9qkh0rsooc8d t412;
                                    GM_ST(uint8_t, ((uint8_t *)&t412 + 0), ((uint8_t)0ULL));
                                    uint8_t t413 = gm_f_clause_may_break_iuou7ii(t406, t411);
                                    if (!t413) {
                                        goto gm_lb77;
                                    }
                                    gm_l59 = ((uint8_t)1);
                                    goto gm_lb76;
                                }
gm_lb77:;
                            }
gm_lb76:;
                            {
                                {
                                    {
                                        {
                                            uint8_t t414 = (uint8_t)((((uint8_t *)&gm_l63))[8] != 0);
                                            if (t414) {
                                                goto gm_lb81;
                                            }
                                            gm_l75 = ((uint8_t)1);
                                            goto gm_lb80;
                                        }
gm_lb81:;
                                        {
                                            gm_l75 = ((uint8_t)0);
                                            goto gm_lb80;
                                        }
gm_lb82:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 111, 12);
                                    }
gm_lb80:;
                                    uint8_t t415 = gm_l75;
                                    if (!t415) {
                                        goto gm_lb79;
                                    }
                                    {
                                        {
                                            uint8_t t416 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l62) + 48)) != 0);
                                            if (t416) {
                                                goto gm_lb84;
                                            }
                                            gm_l76 = ((uint8_t)1);
                                            goto gm_lb83;
                                        }
gm_lb84:;
                                        {
                                            gm_l76 = ((uint8_t)0);
                                            goto gm_lb83;
                                        }
gm_lb85:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 111, 30);
                                    }
gm_lb83:;
                                    uint8_t t417 = gm_l76;
                                    if (!t417) {
                                        goto gm_lb79;
                                    }
                                    void * t418 = F.l0;
                                    void * t419 = gm_l2;
                                    void * t420 = (void *)((uint8_t *)&gm_l20);
                                    void * t421 = (void *)((uint8_t *)&F.l62);
                                    void * t422 = (void *)((uint8_t *)&gm_l18);
                                    gm_b0_1 t423 = gm_f_missing_decl_clause_9p74ovr((void *)NULL, cx, NULL, t418, t419, t420, t421, t422);
                                    if (gm_unw.kind) {
                                        goto gm_ll391;
                                    }
                                    goto gm_lb73;
                                }
gm_lb79:;
                            }
gm_lb78:;
                            {
                                void * t424 = F.l0;
                                void * t425 = (void *)((uint8_t *)&gm_l20);
                                void * t426 = (void *)((uint8_t *)&F.l62);
                                gm_f_clause_signature_9v4rkv8((void *)&gm_l65, (void *)NULL, cx, NULL, t424, t425, t426);
                                if (gm_unw.kind) {
                                    goto gm_ll391;
                                }
                            }
                            {
                                gm_trqfvmjtt4sij t427;
                                gm_f_list_af74s0q((void *)&t427, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll391;
                                }
                                F.l66 = t427;
                            }
                            void * t428 = (void *)((uint8_t *)&F.l66);
                            gm_b16_8 t429 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                            gm_b16_8 t430 = GM_LD(gm_b16_8, ((uint8_t *)&t429));
                            gm_b0_1 t431 = gm_f_extend_vi643oe((void *)NULL, cx, NULL, t428, t430);
                            if (gm_unw.kind) {
                                goto gm_ll391;
                            }
                            {
                                void * t432 = (void *)((uint8_t *)&F.l66);
                                gm_b16_8 t433;
                                GM_ST(void *, (uint8_t *)&t433, (void *)(gm_sho5nuaja1vvf));
                                GM_ST(uintptr_t, (uint8_t *)&t433 + 8, (uintptr_t)(4));
                                gm_t88rcucg1b7uk t434 = gm_l17;
                                void * t435 = gm_l2;
                                void * t436 = GM_LD(void *, (((uint8_t *)t435) + 32));
                                gm_tl874t2atnlh3 t437 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t436) + 80));
                                gm_t9805qtonbsag t438;
                                memset(&t438, 0, sizeof t438);
                                gm_t5v0c8ia6a5mo t439;
                                GM_ST(uint8_t, (uint8_t *)&t439 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&t439 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&t439 + 52, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t439 + 0), t433);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t439 + 16), t434);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t439 + 20), t437);
                                GM_ST(void *, ((uint8_t *)&t439 + 32), ((void *)0));
                                GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t439 + 40), t438);
                                GM_ST(uint8_t, ((uint8_t *)&t439 + 48), ((uint8_t)0));
                                gm_b0_1 t440 = gm_f_push_o8u01sh((void *)NULL, cx, NULL, t432, &t439);
                                if (gm_unw.kind) {
                                    goto gm_ll391;
                                }
                            }
                            void * t441 = (void *)((uint8_t *)&F.l66);
                            gm_b16_8 t442 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l65));
                            gm_b16_8 t443 = GM_LD(gm_b16_8, ((uint8_t *)&t442));
                            gm_b0_1 t444 = gm_f_extend_vi643oe((void *)NULL, cx, NULL, t441, t443);
                            if (gm_unw.kind) {
                                goto gm_ll391;
                            }
                            {
                                {
                                    uint8_t t445 = (uint8_t)((((uint8_t *)&gm_l63))[8] != 0);
                                    if (!t445) {
                                        goto gm_lb87;
                                    }
                                    uint64_t t446 = GM_LD(uint64_t, ((uint8_t *)&gm_l63));
                                    gm_l67 = t446;
                                    void * t447 = gm_l2;
                                    void * t448 = GM_LD(void *, (((uint8_t *)t447) + 64));
                                    uint64_t t449 = GM_LD(uint64_t, ((((uint8_t *)t447) + 64) + 8));
                                    uint64_t t450 = gm_l67;
                                    if ((uintptr_t)t450 >= (uintptr_t)(t449)) gm_trap_index((uintptr_t)t450, t449, gm_srcgr2mvgis129a, 121, 33);
                                    gm_tl874t2atnlh3 t451 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t448) + (uintptr_t)t450 * 72) + 56));
                                    gm_l68 = t451;
                                    goto gm_lb86;
                                }
gm_lb87:;
                                void * t452 = gm_l2;
                                gm_tl874t2atnlh3 t453 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t452) + 80));
                                gm_l68 = t453;
                            }
gm_lb86:;
                            void * t454 = F.l0;
                            gm_b16_8 t455 = GM_LD(gm_b16_8, ((uint8_t *)&F.l62));
                            gm_tl874t2atnlh3 t456 = gm_l68;
                            uint64_t t457 = gm_l1;
                            gm_b16_8 t458 = GM_LD(gm_b16_8, ((uint8_t *)&F.l66));
                            gm_t88rcucg1b7uk t459 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l65) + 16));
                            gm_tnpifv20irnph t460 = gm_l18;
                            gm_t9qkh0rsooc8d t461;
                            GM_ST(uint8_t, ((uint8_t *)&t461 + 0), ((uint8_t)2ULL));
                            uint32_t t462 = gm_f_new_nested_fn_r5u4ioo((void *)NULL, cx, NULL, t454, t461, t455, t456, t457, t458, t459, t460);
                            if (gm_unw.kind) {
                                goto gm_ll391;
                            }
                            gm_l69 = t462;
                            void * t463 = F.l0;
                            void * t464 = GM_LD(void *, (((uint8_t *)t463) + 440));
                            uint64_t t465 = GM_LD(uint64_t, ((((uint8_t *)t463) + 440) + 8));
                            uint32_t t466 = gm_l69;
                            if ((uintptr_t)t466 >= (uintptr_t)(t465)) gm_trap_index((uintptr_t)t466, t465, gm_srcgr2mvgis129a, 124, 9);
                            gm_b16_8 t467 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                            GM_ST(gm_b16_8, ((((uint8_t *)t464) + (uintptr_t)t466 * 200) + 80), t467);
                            void * t468 = (void *)((uint8_t *)&F.l58);
                            uint32_t t469 = gm_l69;
                            gm_b0_1 t470 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t468, t469);
                            if (gm_unw.kind) {
                                goto gm_ll391;
                            }
                            {
                                {
                                    uint8_t t471 = (uint8_t)((((uint8_t *)&gm_l63))[8] != 0);
                                    if (!t471) {
                                        goto gm_lb89;
                                    }
                                    uint64_t t472 = GM_LD(uint64_t, ((uint8_t *)&gm_l63));
                                    gm_l70 = t472;
                                    {
                                        void * t473 = F.l0;
                                        void * t474 = (void *)(((uint8_t *)t473) + 776);
                                        uint64_t t475 = gm_l1;
                                        void * t476 = gm_l2;
                                        void * t477 = GM_LD(void *, (((uint8_t *)t476) + 64));
                                        uint64_t t478 = GM_LD(uint64_t, ((((uint8_t *)t476) + 64) + 8));
                                        uint64_t t479 = gm_l70;
                                        if ((uintptr_t)t479 >= (uintptr_t)(t478)) gm_trap_index((uintptr_t)t479, t478, gm_srcgr2mvgis129a, 127, 80);
                                        void * t480 = (void *)(((uint8_t *)t477) + (uintptr_t)t479 * 72);
                                        gm_taordiq61jj46 t481;
                                        memset(&t481, 0, sizeof t481);
                                        uint32_t t482 = gm_l69;
                                        gm_t9qkh0rsooc8d t483 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l62) + 16));
                                        gm_tiilmfd16v3fc t484 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l20));
                                        gm_t0aj6h9h7p3om t485;
                                        GM_ST(uint8_t, (uint8_t *)&t485 + 45, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t485 + 46, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t485 + 0), t475);
                                        GM_ST(void *, ((uint8_t *)&t485 + 8), t480);
                                        GM_ST(gm_taordiq61jj46, ((uint8_t *)&t485 + 16), t481);
                                        GM_ST(uint32_t, ((uint8_t *)&t485 + 40), t482);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t485 + 44), t483);
                                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t485 + 48), t484);
                                        gm_b0_1 t486 = gm_f_push_qkkb0em((void *)NULL, cx, NULL, t474, &t485);
                                        if (gm_unw.kind) {
                                            goto gm_ll391;
                                        }
                                    }
                                    goto gm_lb88;
                                }
gm_lb89:;
                                {
                                    {
                                        uint8_t t487 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l62) + 48)) != 0);
                                        if (!t487) {
                                            goto gm_lb91;
                                        }
                                        void * t488 = GM_LD(void *, (((uint8_t *)&F.l62) + 48));
                                        gm_l71 = t488;
                                        {
                                            void * t489 = F.l0;
                                            void * t490 = (void *)(((uint8_t *)t489) + 776);
                                            uint64_t t491 = gm_l1;
                                            void * t492 = gm_l71;
                                            uint64_t t493 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 16));
                                            gm_ttf6i6v1da8cm t494;
                                            GM_ST(void *, ((uint8_t *)&t494 + 0), t492);
                                            GM_ST(uint64_t, ((uint8_t *)&t494 + 8), t493);
                                            gm_taordiq61jj46 t495;
                                            GM_ST(uint8_t, (uint8_t *)&t495 + 17, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t495 + 18, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t495 + 20, 0);
                                            GM_ST(gm_ttf6i6v1da8cm, ((uint8_t *)&t495), t494);
                                            ((uint8_t *)&t495)[16] = 1;
                                            uint32_t t496 = gm_l69;
                                            gm_t9qkh0rsooc8d t497 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l62) + 16));
                                            gm_tiilmfd16v3fc t498 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l20));
                                            gm_t0aj6h9h7p3om t499;
                                            GM_ST(uint8_t, (uint8_t *)&t499 + 45, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t499 + 46, 0);
                                            GM_ST(uint64_t, ((uint8_t *)&t499 + 0), t491);
                                            GM_ST(void *, ((uint8_t *)&t499 + 8), ((void *)0));
                                            GM_ST(gm_taordiq61jj46, ((uint8_t *)&t499 + 16), t495);
                                            GM_ST(uint32_t, ((uint8_t *)&t499 + 40), t496);
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t499 + 44), t497);
                                            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t499 + 48), t498);
                                            gm_b0_1 t500 = gm_f_push_qkkb0em((void *)NULL, cx, NULL, t490, &t499);
                                            if (gm_unw.kind) {
                                                goto gm_ll391;
                                            }
                                        }
                                        goto gm_lb90;
                                    }
gm_lb91:;
                                }
gm_lb90:;
                            }
gm_lb88:;
                            goto gm_lb74;
                        }
gm_lb75:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 108, 5);
                    }
gm_lb74:;
                }
gm_lb73:;
                uint64_t t501 = gm_l61;
                uint64_t t502 = (uint64_t)((uint64_t)t501 + (uint64_t)((uint64_t)1ULL));
                gm_l61 = t502;
            }
        }
        goto gm_ls503;
gm_ll391:;
        if (gm_unw.frame == &F.h && gm_unw.label == 11) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb71; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb73; }
        }
        goto gm_lad;
gm_ls503:;
gm_lb71:;
    }
    {
        uint64_t t504 = GM_LD(uint64_t, (((uint8_t *)&F.l21) + 8));
        uint8_t t505 = ((t504 == ((uint64_t)0ULL)));
        if (t505) {
            void * t506 = F.l0;
            void * t507 = (void *)(((uint8_t *)t506) + 640);
            gm_t88rcucg1b7uk t508 = gm_l17;
            gm_tnpifv20irnph t509 = gm_l18;
            gm_b16_8 t510 = GM_LD(gm_b16_8, ((uint8_t *)&F.l58));
            uint8_t t511 = gm_l59;
            gm_tiilmfd16v3fc t512 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l20));
            gm_tme3qhp89m2de t513;
            GM_ST(uint32_t, (uint8_t *)&t513 + 28, 0);
            GM_ST(uint8_t, (uint8_t *)&t513 + 65, 0);
            GM_ST(uint16_t, (uint8_t *)&t513 + 66, 0);
            GM_ST(uint32_t, (uint8_t *)&t513 + 68, 0);
            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t513 + 0), t512);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t513 + 24), t508);
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t513 + 32), t509);
            GM_ST(gm_b16_8, ((uint8_t *)&t513 + 48), t510);
            GM_ST(uint8_t, ((uint8_t *)&t513 + 64), t511);
            gm_b0_1 t514 = gm_f_push_mi6l2kj((void *)NULL, cx, NULL, t507, &t513);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t515 = F.l0;
            void * t516 = (void *)(((uint8_t *)t515) + 688);
            gm_b16_8 t517 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
            gm_t88rcucg1b7uk t518 = gm_l17;
            gm_tnpifv20irnph t519 = gm_l18;
            gm_b16_8 t520 = GM_LD(gm_b16_8, ((uint8_t *)&F.l58));
            uint8_t t521 = gm_l59;
            void * t522 = gm_l2;
            gm_tl874t2atnlh3 t523 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t522) + 80));
            gm_tiilmfd16v3fc t524 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l20));
            gm_tcma96a9cuhj7 t525;
            GM_ST(uint32_t, (uint8_t *)&t525 + 44, 0);
            GM_ST(uint8_t, (uint8_t *)&t525 + 81, 0);
            GM_ST(uint16_t, (uint8_t *)&t525 + 82, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t525 + 0), t517);
            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t525 + 16), t524);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t525 + 40), t518);
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t525 + 48), t519);
            GM_ST(gm_b16_8, ((uint8_t *)&t525 + 64), t520);
            GM_ST(uint8_t, ((uint8_t *)&t525 + 80), t521);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t525 + 84), t523);
            gm_b0_1 t526 = gm_f_push_9gv7k4m((void *)NULL, cx, NULL, t516, &t525);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_handler_gd3gpcg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_declare_handler_gd3gpcg F;
    uint64_t gm_l1; /* module */
    void * gm_l2; /* h */
    gm_b16_8 gm_l4; /* ps */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_tnnjeerolos0a gm_l8; /* kind */
    gm_t88rcucg1b7uk gm_l9; /* ty */
    void * gm_l10; /* t */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_t08olq97rscn3 gm_l13; /* n */
    uint32_t gm_l14; /* pid */
    gm_t66j1im9ip128 gm_l15; /* saved */
    gm_tqu3m2l3n8mnc gm_l16; /* r */
    gm_t88rcucg1b7uk gm_l17; /* for_ty */
    gm_tnpifv20irnph gm_l18; /* effects */
    gm_b16_8 gm_l19; /* list_ */
    gm_tiilmfd16v3fc gm_l20; /* eref */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint32_t gm_l25; /* g */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint32_t gm_l30; /* g */
    uint8_t gm_l32; /* duplicate */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* k */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint8_t gm_l46; /* all */
    gm_b16_8 gm_l47; /* <tmp> */
    uint64_t gm_l48; /* <tmp> */
    uint64_t gm_l49; /* i */
    gm_b16_8 gm_l51; /* <tmp> */
    uint64_t gm_l52; /* <tmp> */
    uint8_t gm_l54; /* known */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    uint8_t gm_l59; /* exits */
    gm_b16_8 gm_l60; /* <tmp> */
    uint64_t gm_l61; /* <tmp> */
    gm_tf5srh4mp4b3i gm_l63; /* found */
    uint64_t gm_l64; /* ci */
    gm_tep2drsl9408b gm_l65; /* sig */
    uint64_t gm_l67; /* ci */
    gm_tl874t2atnlh3 gm_l68; /* at */
    uint32_t gm_l69; /* fn_id */
    uint64_t gm_l70; /* ci */
    void * gm_l71; /* d */
    GM_STACK_CHECK(&F, 4601u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l72;
    uint8_t gm_l73;
    gm_tdr8bh2bm3fc8 gm_l74;
    uint8_t gm_l75;
    uint8_t gm_l76;
    {
        gm_trqfvmjtt4sij t93;
        gm_f_list_af74s0q_sso7d0d((void *)&t93, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t93;
        {
            {
                void * t94 = gm_l2;
                uint8_t t95 = (uint8_t)((((uint8_t *)t94))[16] != 0);
                if (!t95) {
                    goto gm_lb2;
                }
                gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)t94));
                gm_l4 = t96;
                gm_b16_8 t97 = gm_l4;
                gm_l5 = t97;
                gm_l6 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t99 = gm_l6;
                        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint8_t t101 = (t99 < t100);
                        if (!t101) {
                            goto gm_lb3;
                        }
                        {
                            void * t102 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint64_t t104 = gm_l6;
                            {
                                {
                                    memmove(((uint8_t *)&F.l7), (((uint8_t *)t102) + (uintptr_t)t104 * 56), 56);
                                    gm_tnnjeerolos0a t105;
                                    GM_ST(uint8_t, (uint8_t *)&t105 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t105 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t105 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)0ULL));
                                    gm_l8 = t105;
                                    void * t106 = F.l0;
                                    void * t107 = (void *)(((uint8_t *)t106) + 8);
                                    gm_t88rcucg1b7uk t108 = gm_f_type_ty_9ph2gbr_sso7d0d((void *)NULL, cx, NULL, t107);
                                    if (gm_unw.kind) {
                                        goto gm_ll98;
                                    }
                                    gm_l9 = t108;
                                    {
                                        {
                                            uint8_t t109 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l7) + 24)) != 0);
                                            if (!t109) {
                                                goto gm_lb9;
                                            }
                                            void * t110 = GM_LD(void *, (((uint8_t *)&F.l7) + 24));
                                            gm_l10 = t110;
                                            void * t111 = gm_l10;
                                            uint8_t t112 = gm_f_is_effects_kind_uutbf9u(t111);
                                            if (t112) {
                                                gm_tnnjeerolos0a t113;
                                                GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t113 + 4, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)1ULL));
                                                gm_l8 = t113;
                                            } else {
                                                void * t114 = gm_l10;
                                                {
                                                    {
                                                        uint8_t t115 = GM_LD(uint8_t, ((((uint8_t *)t114) + 8) + 0));
                                                        uint8_t t116 = (uint8_t)(t115 == ((uint8_t)6ULL));
                                                        if (!t116) {
                                                            goto gm_lb11;
                                                        }
                                                        gm_l73 = ((uint8_t)1);
                                                        goto gm_lb10;
                                                    }
gm_lb11:;
                                                    {
                                                        gm_l73 = ((uint8_t)0);
                                                        goto gm_lb10;
                                                    }
gm_lb12:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 28, 32);
                                                }
gm_lb10:;
                                                uint8_t t117 = gm_l73;
                                                if (t117) {
                                                    void * t118 = gm_l10;
                                                    gm_b16_8 t119;
                                                    GM_ST(void *, (uint8_t *)&t119, (void *)(gm_s2737i1iq57nf));
                                                    GM_ST(uintptr_t, (uint8_t *)&t119 + 8, (uintptr_t)(4));
                                                    uint8_t t120 = gm_f_ident_is_uo88ron(t118, t119);
                                                    gm_l72 = t120;
                                                } else {
                                                    gm_l72 = ((uint8_t)0);
                                                }
                                                uint8_t t121 = gm_l72;
                                                uint8_t t122 = (uint8_t)!t121;
                                                if (t122) {
                                                    void * t123 = F.l0;
                                                    uint64_t t124 = gm_l1;
                                                    void * t125 = gm_l10;
                                                    gm_t88rcucg1b7uk t126 = gm_f_resolve_type_jjodbei_sso7d0d((void *)NULL, cx, NULL, t123, t124, t125);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll98;
                                                    }
                                                    gm_l9 = t126;
                                                    gm_t88rcucg1b7uk t127 = gm_l9;
                                                    gm_tnnjeerolos0a t128;
                                                    GM_ST(uint8_t, (uint8_t *)&t128 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t128 + 2, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)2ULL));
                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t128 + 4), t127);
                                                    gm_l8 = t128;
                                                }
                                            }
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                        void * t129 = F.l0;
                                        gm_tl874t2atnlh3 t130 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l7) + 40));
                                        gm_b16_8 t131;
                                        GM_ST(void *, (uint8_t *)&t131, (void *)(gm_shqja2jbdo2o0));
                                        GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(57));
                                        gm_b0_1 t132 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t129, t130, t131);
                                        if (gm_unw.kind) {
                                            goto gm_ll98;
                                        }
                                        goto gm_lb5;
                                    }
gm_lb8:;
                                    gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                    gm_l11 = t133;
                                    gm_l12 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t135 = gm_l12;
                                            uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                            uint8_t t137 = (t135 < t136);
                                            if (!t137) {
                                                goto gm_lb13;
                                            }
                                            {
                                                void * t138 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                                uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                uint64_t t140 = gm_l12;
                                                {
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&gm_l13), (((uint8_t *)t138) + (uintptr_t)t140 * 32), 32);
                                                        }
                                                        void * t141 = F.l0;
                                                        gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                                        gm_tnnjeerolos0a t143 = gm_l8;
                                                        uint32_t t144 = gm_f_new_param_7010dt4_sso7d0d((void *)NULL, cx, NULL, t141, t142, t143);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll134;
                                                        }
                                                        gm_l14 = t144;
                                                        {
                                                            void * t145 = (void *)((uint8_t *)&F.l3);
                                                            gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                                                            gm_t88rcucg1b7uk t147 = gm_l9;
                                                            void * t148 = gm_l2;
                                                            gm_tl874t2atnlh3 t149 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t148) + 80));
                                                            uint32_t t150 = gm_l14;
                                                            gm_t9805qtonbsag t151;
                                                            GM_ST(uint8_t, (uint8_t *)&t151 + 5, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t151 + 6, 0);
                                                            GM_ST(uint32_t, ((uint8_t *)&t151), t150);
                                                            ((uint8_t *)&t151)[4] = 1;
                                                            gm_t5v0c8ia6a5mo t152;
                                                            GM_ST(uint8_t, (uint8_t *)&t152 + 49, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t152 + 50, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t152 + 52, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t152 + 0), t146);
                                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t152 + 16), t147);
                                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t152 + 20), t149);
                                                            GM_ST(void *, ((uint8_t *)&t152 + 32), ((void *)0));
                                                            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t152 + 40), t151);
                                                            GM_ST(uint8_t, ((uint8_t *)&t152 + 48), ((uint8_t)0));
                                                            gm_b0_1 t153 = gm_f_push_o8u01sh_sso7d0d((void *)NULL, cx, NULL, t145, &t152);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll134;
                                                            }
                                                        }
                                                        goto gm_lb16;
                                                    }
gm_lb17:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 36, 13);
                                                }
gm_lb16:;
                                            }
gm_lb15:;
                                            uint64_t t154 = gm_l12;
                                            uint64_t t155 = (uint64_t)((uint64_t)t154 + (uint64_t)((uint64_t)1ULL));
                                            gm_l12 = t155;
                                        }
                                    }
                                    goto gm_ls156;
gm_ll134:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb13; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb15; }
                                    }
                                    goto gm_ll98;
gm_ls156:;
gm_lb13:;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 22, 9);
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint64_t t157 = gm_l6;
                        uint64_t t158 = (uint64_t)((uint64_t)t157 + (uint64_t)((uint64_t)1ULL));
                        gm_l6 = t158;
                    }
                }
                goto gm_ls159;
gm_ll98:;
                if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb3; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb5; }
                }
                goto gm_lad;
gm_ls159:;
gm_lb3:;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        void * t160 = F.l0;
        gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&t161));
        gm_f_scope_type_params_2di4dm5_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t160, t162);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t163 = F.l0;
        uint64_t t164 = gm_l1;
        void * t165 = gm_l2;
        void * t166 = GM_LD(void *, (((uint8_t *)t165) + 24));
        gm_f_resolve_effect_ref_bggirs2_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t163, t164, t166);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t167 = F.l0;
        uint64_t t168 = gm_l1;
        void * t169 = gm_l2;
        void * t170 = GM_LD(void *, (((uint8_t *)t169) + 32));
        gm_t88rcucg1b7uk t171 = gm_f_resolve_type_jjodbei_sso7d0d((void *)NULL, cx, NULL, t167, t168, t170);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t171;
        gm_tnpifv20irnph t172 = gm_f_empty_effects_r0iv3pv();
        gm_l18 = t172;
        {
            {
                void * t173 = gm_l2;
                uint8_t t174 = (uint8_t)(((((uint8_t *)t173) + 40))[16] != 0);
                if (!t174) {
                    goto gm_lb19;
                }
                gm_b16_8 t175 = GM_LD(gm_b16_8, (((uint8_t *)t173) + 40));
                gm_l19 = t175;
                void * t176 = F.l0;
                uint64_t t177 = gm_l1;
                gm_b16_8 t178 = gm_l19;
                gm_b16_8 t179 = GM_LD(gm_b16_8, ((uint8_t *)&t178));
                gm_tnpifv20irnph t180 = gm_f_resolve_effect_list_uhjlh6o_sso7d0d((void *)NULL, cx, NULL, t176, t177, t179);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l18 = t180;
                goto gm_lb18;
            }
gm_lb19:;
        }
gm_lb18:;
        void * t181 = F.l0;
        gm_f_unscope_type_params_bofhhep(t181, &(*(gm_t66j1im9ip128 *)((uint8_t *)&gm_l15)));
        uint8_t t182 = (uint8_t)((((uint8_t *)&gm_l16))[24] != 0);
        if (t182) {
            memmove(((uint8_t *)&gm_l20), ((uint8_t *)&gm_l16), 24);
        } else {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t183 = F.l0;
        void * t184 = (void *)(((uint8_t *)t183) + 8);
        gm_t88rcucg1b7uk t185 = gm_l17;
        uint8_t t186 = gm_f_is_error_8k27gd1(t184, GM_CONV(gm_csguankko4lmhd, t185));
        if (t186) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        gm_trqfvmjtt4sij t187;
        gm_f_list_go2qg0b_sso7d0d((void *)&t187, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l21 = t187;
        gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_l22 = t188;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t190 = gm_l23;
                uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                uint8_t t192 = (t190 < t191);
                if (!t192) {
                    goto gm_lb20;
                }
                {
                    void * t193 = GM_LD(void *, ((uint8_t *)&gm_l22));
                    uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint64_t t195 = gm_l23;
                    {
                        {
                            memmove(((uint8_t *)&F.l24), (((uint8_t *)t193) + (uintptr_t)t195 * 56), 56);
                            {
                                {
                                    uint8_t t196 = (uint8_t)(((((uint8_t *)&F.l24) + 40))[4] != 0);
                                    if (!t196) {
                                        goto gm_lb26;
                                    }
                                    uint32_t t197 = GM_LD(uint32_t, (((uint8_t *)&F.l24) + 40));
                                    gm_l25 = t197;
                                    void * t198 = (void *)((uint8_t *)&F.l21);
                                    uint32_t t199 = gm_l25;
                                    gm_b0_1 t200 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t198, t199);
                                    if (gm_unw.kind) {
                                        goto gm_ll189;
                                    }
                                    goto gm_lb25;
                                }
gm_lb26:;
                            }
gm_lb25:;
                            goto gm_lb23;
                        }
gm_lb24:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 51, 5);
                    }
gm_lb23:;
                }
gm_lb22:;
                uint64_t t201 = gm_l23;
                uint64_t t202 = (uint64_t)((uint64_t)t201 + (uint64_t)((uint64_t)1ULL));
                gm_l23 = t202;
            }
        }
        goto gm_ls203;
gm_ll189:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb20; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb22; }
        }
        goto gm_lad;
gm_ls203:;
gm_lb20:;
    }
    {
        uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&F.l21) + 8));
        uint8_t t205 = (t204 > ((uint64_t)0ULL));
        if (t205) {
            gm_trqfvmjtt4sij t206;
            gm_f_list_go2qg0b_sso7d0d((void *)&t206, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l26 = t206;
            void * t207 = F.l0;
            gm_t88rcucg1b7uk t208 = gm_l17;
            gm_closure t209 = ((gm_closure){(void *)gm_f_fn_ghsfpgh, (void *)&F.h, cx});
            gm_f_walk_v858co7(t207, GM_CONV(gm_csguankko4lmhd, t208), t209);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t210 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            gm_l27 = t210;
            gm_l28 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t212 = gm_l28;
                    uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                    uint8_t t214 = (t212 < t213);
                    if (!t214) {
                        goto gm_lb27;
                    }
                    {
                        void * t215 = GM_LD(void *, ((uint8_t *)&gm_l27));
                        uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                        uint64_t t217 = gm_l28;
                        {
                            {
                                memmove(((uint8_t *)&F.l29), (((uint8_t *)t215) + (uintptr_t)t217 * 56), 56);
                                uint8_t t218 = (uint8_t)(((((uint8_t *)&F.l29) + 40))[4] != 0);
                                if (t218) {
                                    uint32_t t219 = GM_LD(uint32_t, (((uint8_t *)&F.l29) + 40));
                                    gm_l30 = t219;
                                } else {
                                    goto gm_lb29;
                                }
                                uint32_t t220 = gm_l30;
                                gm_b16_8 t221 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                uint8_t t222 = 0;
                                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t221) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t221))) + i * 4, ((uint8_t *)&t220))) { t222 = 1; break; }
                                uint8_t t223 = (uint8_t)(!t222);
                                if (t223) {
                                    void * t224 = F.l0;
                                    void * t225 = gm_l2;
                                    gm_tl874t2atnlh3 t226 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t225) + 80));
                                    gm_b16_8 t227 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                                    gm_tnpifv20irnph t228;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t228 + 0), t227);
                                    gm_b16_8 t229 = gm_f_format_mgpfvh0_sso7d0d((void *)NULL, cx, NULL, t228);
                                    if (gm_unw.kind) {
                                        goto gm_ll211;
                                    }
                                    gm_b16_8 t230 = GM_LD(gm_b16_8, ((uint8_t *)&t229));
                                    gm_b0_1 t231 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t224, t226, t230);
                                    if (gm_unw.kind) {
                                        goto gm_ll211;
                                    }
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
                                goto gm_lb30;
                            }
gm_lb31:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 59, 9);
                        }
gm_lb30:;
                    }
gm_lb29:;
                    uint64_t t232 = gm_l28;
                    uint64_t t233 = (uint64_t)((uint64_t)t232 + (uint64_t)((uint64_t)1ULL));
                    gm_l28 = t233;
                }
            }
            goto gm_ls234;
gm_ll211:;
            if (gm_unw.frame == &F.h && gm_unw.label == 3) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb27; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb29; }
            }
            goto gm_lad;
gm_ls234:;
gm_lb27:;
        }
        void * t235 = F.l0;
        void * t236 = GM_LD(void *, (((uint8_t *)t235) + 1144));
        uint64_t t237 = GM_LD(uint64_t, ((((uint8_t *)t235) + 1144) + 8));
        uint32_t t238 = GM_LD(uint32_t, ((uint8_t *)&gm_l20));
        if ((uintptr_t)t238 >= (uintptr_t)(t237)) gm_trap_index((uintptr_t)t238, t237, gm_srcgr2mvgis129a, 67, 13);
        memmove(((uint8_t *)&F.l31), (((uint8_t *)t236) + (uintptr_t)t238 * 56), 56);
        gm_l32 = ((uint8_t)0);
        uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l21) + 8));
        uint8_t t240 = ((t239 == ((uint64_t)0ULL)));
        if (t240) {
            void * t241 = F.l0;
            gm_b16_8 t242 = GM_LD(gm_b16_8, (((uint8_t *)t241) + 640));
            gm_l33 = t242;
            gm_l34 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t244 = gm_l34;
                    uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                    uint8_t t246 = (t244 < t245);
                    if (!t246) {
                        goto gm_lb32;
                    }
                    {
                        void * t247 = GM_LD(void *, ((uint8_t *)&gm_l33));
                        uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                        uint64_t t249 = gm_l34;
                        {
                            {
                                memmove(((uint8_t *)&F.l35), (((uint8_t *)t247) + (uintptr_t)t249 * 72), 72);
                                {
                                    {
                                        void * t250 = (void *)((uint8_t *)&F.l35);
                                        void * t251 = (void *)((uint8_t *)&gm_l20);
                                        int32_t t252 = gm_f_cmp_ref_8ntrqll(t250, t251);
                                        uint8_t t253 = ((t252 == ((int32_t)0LL)));
                                        if (!t253) {
                                            goto gm_lb38;
                                        }
                                        gm_t88rcucg1b7uk t254 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l35) + 24));
                                        gm_t88rcucg1b7uk t255 = gm_l17;
                                        uint8_t t256 = (gm_eq9m6mvtmgde(((uint8_t *)&t254), ((uint8_t *)&t255)));
                                        if (!t256) {
                                            goto gm_lb38;
                                        }
                                        gm_l32 = ((uint8_t)1);
                                        goto gm_lb37;
                                    }
gm_lb38:;
                                }
gm_lb37:;
                                goto gm_lb35;
                            }
gm_lb36:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 72, 9);
                        }
gm_lb35:;
                    }
gm_lb34:;
                    uint64_t t257 = gm_l34;
                    uint64_t t258 = (uint64_t)((uint64_t)t257 + (uint64_t)((uint64_t)1ULL));
                    gm_l34 = t258;
                }
            }
gm_lb32:;
            uint8_t t259 = gm_l32;
            uint8_t t260 = (uint8_t)!t259;
            if (t260) {
                gm_l37 = ((uint64_t)0ULL);
                void * t261 = F.l0;
                uint64_t t262 = GM_LD(uint64_t, ((((uint8_t *)t261) + 688) + 8));
                gm_l36 = t262;
                {
                    for (;;) {
                        uint64_t t264 = gm_l37;
                        uint64_t t265 = gm_l36;
                        uint8_t t266 = (t264 < t265);
                        if (!t266) {
                            goto gm_lb39;
                        }
                        {
                            {
                                {
                                    uint64_t t267 = gm_l37;
                                    gm_l38 = t267;
                                    void * t268 = F.l0;
                                    uint64_t t269 = gm_l38;
                                    void * t270 = (void *)((uint8_t *)&gm_l20);
                                    gm_t88rcucg1b7uk t271 = gm_l17;
                                    uint8_t t272 = gm_f_template_instance_is_ovv1pcj_sso7d0d((void *)NULL, cx, NULL, t268, t269, t270, t271);
                                    if (gm_unw.kind) {
                                        goto gm_ll263;
                                    }
                                    if (t272) {
                                        gm_l32 = ((uint8_t)1);
                                    }
                                    goto gm_lb42;
                                }
gm_lb43:;
                                gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 76, 13);
                            }
gm_lb42:;
                        }
gm_lb41:;
                        uint64_t t273 = gm_l37;
                        uint64_t t274 = (uint64_t)((uint64_t)t273 + (uint64_t)((uint64_t)1ULL));
                        gm_l37 = t274;
                    }
                }
                goto gm_ls275;
gm_ll263:;
                if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                if (gm_unw.kind == GM_BREAK) {
                gm_unw.kind = GM_NONE; goto gm_lb39; }
                if (gm_unw.kind == GM_CONTINUE) {
                gm_unw.kind = GM_NONE; goto gm_lb41; }
                }
                goto gm_lad;
gm_ls275:;
gm_lb39:;
            }
        } else {
            {
                gm_b16_8 t276 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                gm_t88rcucg1b7uk t277 = gm_l17;
                gm_tnpifv20irnph t278 = gm_l18;
                gm_tiilmfd16v3fc t279 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l20));
                gm_b16_8 t280 = gm_f_empty_slice_d914i5u();
                void * t281 = gm_l2;
                gm_tl874t2atnlh3 t282 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t281) + 80));
                gm_tcma96a9cuhj7 t283;
                GM_ST(uint32_t, (uint8_t *)&t283 + 44, 0);
                GM_ST(uint8_t, (uint8_t *)&t283 + 81, 0);
                GM_ST(uint16_t, (uint8_t *)&t283 + 82, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t283 + 0), t276);
                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t283 + 16), t279);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t283 + 40), t277);
                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t283 + 48), t278);
                GM_ST(gm_b16_8, ((uint8_t *)&t283 + 64), t280);
                GM_ST(uint8_t, ((uint8_t *)&t283 + 80), ((uint8_t)1));
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t283 + 84), t282);
                F.l39 = t283;
            }
            void * t284 = F.l0;
            gm_b16_8 t285 = GM_LD(gm_b16_8, (((uint8_t *)t284) + 640));
            gm_l40 = t285;
            gm_l41 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t287 = gm_l41;
                    uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                    uint8_t t289 = (t287 < t288);
                    if (!t289) {
                        goto gm_lb44;
                    }
                    {
                        void * t290 = GM_LD(void *, ((uint8_t *)&gm_l40));
                        uint64_t t291 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                        uint64_t t292 = gm_l41;
                        {
                            {
                                memmove(((uint8_t *)&F.l42), (((uint8_t *)t290) + (uintptr_t)t292 * 72), 72);
                                void * t293 = F.l0;
                                void * t294 = (void *)((uint8_t *)&F.l39);
                                void * t295 = (void *)((uint8_t *)&F.l42);
                                gm_t88rcucg1b7uk t296 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l42) + 24));
                                uint8_t t297 = gm_f_template_probe_is_d1ep4c6_sso7d0d((void *)NULL, cx, NULL, t293, t294, t295, t296);
                                if (gm_unw.kind) {
                                    goto gm_ll286;
                                }
                                if (t297) {
                                    gm_l32 = ((uint8_t)1);
                                }
                                goto gm_lb47;
                            }
gm_lb48:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 82, 9);
                        }
gm_lb47:;
                    }
gm_lb46:;
                    uint64_t t298 = gm_l41;
                    uint64_t t299 = (uint64_t)((uint64_t)t298 + (uint64_t)((uint64_t)1ULL));
                    gm_l41 = t299;
                }
            }
            goto gm_ls300;
gm_ll286:;
            if (gm_unw.frame == &F.h && gm_unw.label == 6) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb44; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb46; }
            }
            goto gm_lad;
gm_ls300:;
gm_lb44:;
            void * t301 = F.l0;
            gm_b16_8 t302 = GM_LD(gm_b16_8, (((uint8_t *)t301) + 688));
            gm_l43 = t302;
            gm_l44 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t304 = gm_l44;
                    uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                    uint8_t t306 = (t304 < t305);
                    if (!t306) {
                        goto gm_lb49;
                    }
                    {
                        void * t307 = GM_LD(void *, ((uint8_t *)&gm_l43));
                        uint64_t t308 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                        uint64_t t309 = gm_l44;
                        {
                            {
                                memmove(((uint8_t *)&F.l45), (((uint8_t *)t307) + (uintptr_t)t309 * 96), 96);
                                {
                                    {
                                        uint32_t t310 = GM_LD(uint32_t, (((uint8_t *)&F.l45) + 16));
                                        uint32_t t311 = GM_LD(uint32_t, ((uint8_t *)&gm_l20));
                                        uint8_t t312 = ((t310 == t311));
                                        if (!t312) {
                                            goto gm_lb55;
                                        }
                                        void * t313 = F.l0;
                                        gm_t88rcucg1b7uk t314 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l45) + 40));
                                        gm_t88rcucg1b7uk t315 = gm_l17;
                                        uint8_t t316 = gm_f_may_unify_0noeh56(t313, GM_CONV(gm_csguankko4lmhd, t314), GM_CONV(gm_csguankko4lmhd, t315));
                                        if (!t316) {
                                            goto gm_lb55;
                                        }
                                        uint64_t t317 = GM_LD(uint64_t, (((((uint8_t *)&F.l45) + 16) + 8) + 8));
                                        uint64_t t318 = GM_LD(uint64_t, ((((uint8_t *)&gm_l20) + 8) + 8));
                                        uint8_t t319 = ((t317 == t318));
                                        if (!t319) {
                                            goto gm_lb55;
                                        }
                                        gm_l46 = ((uint8_t)1);
                                        gm_b16_8 t320 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l45) + 16) + 8));
                                        gm_l47 = t320;
                                        gm_l48 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t322 = gm_l48;
                                                uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                                uint8_t t324 = (t322 < t323);
                                                if (!t324) {
                                                    goto gm_lb56;
                                                }
                                                {
                                                    {
                                                        uint64_t t325 = gm_l48;
                                                        void * t326 = GM_LD(void *, ((uint8_t *)&gm_l47));
                                                        uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                                        uint64_t t328 = gm_l48;
                                                        gm_toa2vhe3l4hfr t329 = GM_LD(gm_toa2vhe3l4hfr, (((uint8_t *)t326) + (uintptr_t)t328 * 40));
                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l74 + 0), t325);
                                                        GM_ST(gm_toa2vhe3l4hfr, ((uint8_t *)&gm_l74 + 8), t329);
                                                    }
                                                    {
                                                        {
                                                            uint64_t t330 = GM_LD(uint64_t, ((uint8_t *)&gm_l74));
                                                            gm_l49 = t330;
                                                            {
                                                                memmove(((uint8_t *)&F.l50), (((uint8_t *)&gm_l74) + 8), 40);
                                                            }
                                                            {
                                                                void * t331 = F.l0;
                                                                void * t332 = GM_LD(void *, (((uint8_t *)&gm_l20) + 8));
                                                                uint64_t t333 = GM_LD(uint64_t, ((((uint8_t *)&gm_l20) + 8) + 8));
                                                                uint64_t t334 = gm_l49;
                                                                if ((uintptr_t)t334 >= (uintptr_t)(t333)) gm_trap_index((uintptr_t)t334, t333, gm_srcgr2mvgis129a, 89, 48);
                                                                uint8_t t335 = gm_f_arg_may_unify_qmi580g(t331, &(*(gm_toa2vhe3l4hfr *)((uint8_t *)&F.l50)), &(*(gm_toa2vhe3l4hfr *)(((uint8_t *)t332) + (uintptr_t)t334 * 40)));
                                                                uint8_t t336 = (uint8_t)!t335;
                                                                if (t336) {
                                                                    gm_l46 = ((uint8_t)0);
                                                                }
                                                            }
                                                            goto gm_lb59;
                                                        }
gm_lb60:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 88, 17);
                                                    }
gm_lb59:;
                                                }
gm_lb58:;
                                                uint64_t t337 = gm_l48;
                                                uint64_t t338 = (uint64_t)((uint64_t)t337 + (uint64_t)((uint64_t)1ULL));
                                                gm_l48 = t338;
                                            }
                                        }
gm_lb56:;
                                        uint8_t t339 = gm_l46;
                                        if (t339) {
                                            gm_l32 = ((uint8_t)1);
                                        }
                                        goto gm_lb54;
                                    }
gm_lb55:;
                                }
gm_lb54:;
                                goto gm_lb52;
                            }
gm_lb53:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 85, 9);
                        }
gm_lb52:;
                    }
gm_lb51:;
                    uint64_t t340 = gm_l44;
                    uint64_t t341 = (uint64_t)((uint64_t)t340 + (uint64_t)((uint64_t)1ULL));
                    gm_l44 = t341;
                }
            }
gm_lb49:;
        }
    }
    {
        uint8_t t342 = gm_l32;
        if (t342) {
            void * t343 = F.l0;
            void * t344 = gm_l2;
            gm_tl874t2atnlh3 t345 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t344) + 80));
            gm_b16_8 t346 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
            void * t347 = F.l0;
            gm_t88rcucg1b7uk t348 = gm_l17;
            gm_b16_8 t349 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t347, t348);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t350;
            GM_ST(gm_b16_8, ((uint8_t *)&t350 + 0), t346);
            GM_ST(gm_b16_8, ((uint8_t *)&t350 + 16), t349);
            gm_b16_8 t351 = gm_f_format_8h6eueo_sso7d0d((void *)NULL, cx, NULL, &t350);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t352 = GM_LD(gm_b16_8, ((uint8_t *)&t351));
            gm_b0_1 t353 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t343, t345, t352);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t354 = gm_l2;
        gm_b16_8 t355 = GM_LD(gm_b16_8, (((uint8_t *)t354) + 64));
        gm_l51 = t355;
        gm_l52 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t357 = gm_l52;
                uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                uint8_t t359 = (t357 < t358);
                if (!t359) {
                    goto gm_lb61;
                }
                {
                    void * t360 = GM_LD(void *, ((uint8_t *)&gm_l51));
                    uint64_t t361 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                    uint64_t t362 = gm_l52;
                    {
                        {
                            memmove(((uint8_t *)&F.l53), (((uint8_t *)t360) + (uintptr_t)t362 * 72), 72);
                            gm_l54 = ((uint8_t)0);
                            gm_b16_8 t363 = GM_LD(gm_b16_8, (((uint8_t *)&F.l31) + 40));
                            gm_l55 = t363;
                            gm_l56 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t365 = gm_l56;
                                    uint64_t t366 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                    uint8_t t367 = (t365 < t366);
                                    if (!t367) {
                                        goto gm_lb66;
                                    }
                                    {
                                        void * t368 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                        uint64_t t369 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                        uint64_t t370 = gm_l56;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l57), (((uint8_t *)t368) + (uintptr_t)t370 * 56), 56);
                                                gm_b16_8 t371 = GM_LD(gm_b16_8, ((uint8_t *)&F.l57));
                                                gm_b16_8 t372 = GM_LD(gm_b16_8, ((uint8_t *)&F.l53));
                                                uint8_t t373 = (gm_eq0iqiubfm7e(((uint8_t *)&t371), ((uint8_t *)&t372)));
                                                if (t373) {
                                                    gm_l54 = ((uint8_t)1);
                                                }
                                                goto gm_lb69;
                                            }
gm_lb70:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 101, 9);
                                        }
gm_lb69:;
                                    }
gm_lb68:;
                                    uint64_t t374 = gm_l56;
                                    uint64_t t375 = (uint64_t)((uint64_t)t374 + (uint64_t)((uint64_t)1ULL));
                                    gm_l56 = t375;
                                }
                            }
gm_lb66:;
                            uint8_t t376 = gm_l54;
                            uint8_t t377 = (uint8_t)!t376;
                            if (t377) {
                                void * t378 = F.l0;
                                gm_tl874t2atnlh3 t379 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l53) + 16));
                                gm_b16_8 t380 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                                gm_b16_8 t381 = GM_LD(gm_b16_8, ((uint8_t *)&F.l53));
                                gm_t6j6smj7qoctu t382;
                                GM_ST(gm_b16_8, ((uint8_t *)&t382 + 0), t380);
                                GM_ST(gm_b16_8, ((uint8_t *)&t382 + 16), t381);
                                gm_b16_8 t383 = gm_f_format_74vh99o_sso7d0d((void *)NULL, cx, NULL, &t382);
                                if (gm_unw.kind) {
                                    goto gm_ll356;
                                }
                                gm_b16_8 t384 = GM_LD(gm_b16_8, ((uint8_t *)&t383));
                                gm_b0_1 t385 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t378, t379, t384);
                                if (gm_unw.kind) {
                                    goto gm_ll356;
                                }
                            }
                            goto gm_lb64;
                        }
gm_lb65:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 99, 5);
                    }
gm_lb64:;
                }
gm_lb63:;
                uint64_t t386 = gm_l52;
                uint64_t t387 = (uint64_t)((uint64_t)t386 + (uint64_t)((uint64_t)1ULL));
                gm_l52 = t387;
            }
        }
        goto gm_ls388;
gm_ll356:;
        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb61; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb63; }
        }
        goto gm_lad;
gm_ls388:;
gm_lb61:;
    }
    {
        gm_trqfvmjtt4sij t389;
        gm_f_list_go2qg0b_sso7d0d((void *)&t389, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l58 = t389;
        gm_l59 = ((uint8_t)0);
        gm_b16_8 t390 = GM_LD(gm_b16_8, (((uint8_t *)&F.l31) + 40));
        gm_l60 = t390;
        gm_l61 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t392 = gm_l61;
                uint64_t t393 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                uint8_t t394 = (t392 < t393);
                if (!t394) {
                    goto gm_lb71;
                }
                {
                    void * t395 = GM_LD(void *, ((uint8_t *)&gm_l60));
                    uint64_t t396 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                    uint64_t t397 = gm_l61;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l62), (((uint8_t *)t395) + (uintptr_t)t397 * 56), 56);
                            }
                            void * t398 = gm_l2;
                            gm_b16_8 t399 = GM_LD(gm_b16_8, ((uint8_t *)&F.l62));
                            gm_tf5srh4mp4b3i t400 = gm_f_decl_clause_0i5kmeb(t398, t399);
                            gm_l63 = t400;
                            {
                                {
                                    uint8_t t401 = (uint8_t)((((uint8_t *)&gm_l63))[8] != 0);
                                    if (!t401) {
                                        goto gm_lb77;
                                    }
                                    uint64_t t402 = GM_LD(uint64_t, ((uint8_t *)&gm_l63));
                                    gm_l64 = t402;
                                    gm_t9qkh0rsooc8d t403 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l62) + 16));
                                    uint8_t t404 = GM_LD(uint8_t, (((uint8_t *)&t403) + 0));
                                    uint8_t t405 = (uint8_t)(!(t404 == ((uint8_t)0ULL)));
                                    if (!t405) {
                                        goto gm_lb77;
                                    }
                                    void * t406 = F.l0;
                                    void * t407 = gm_l2;
                                    void * t408 = GM_LD(void *, (((uint8_t *)t407) + 64));
                                    uint64_t t409 = GM_LD(uint64_t, ((((uint8_t *)t407) + 64) + 8));
                                    uint64_t t410 = gm_l64;
                                    if ((uintptr_t)t410 >= (uintptr_t)(t409)) gm_trap_index((uintptr_t)t410, t409, gm_srcgr2mvgis129a, 110, 71);
                                    void * t411 = (void *)(((uint8_t *)t408) + (uintptr_t)t410 * 72);
                                    gm_t9qkh0rsooc8d t412;
                                    GM_ST(uint8_t, ((uint8_t *)&t412 + 0), ((uint8_t)0ULL));
                                    uint8_t t413 = gm_f_clause_may_break_iuou7ii(t406, t411);
                                    if (!t413) {
                                        goto gm_lb77;
                                    }
                                    gm_l59 = ((uint8_t)1);
                                    goto gm_lb76;
                                }
gm_lb77:;
                            }
gm_lb76:;
                            {
                                {
                                    {
                                        {
                                            uint8_t t414 = (uint8_t)((((uint8_t *)&gm_l63))[8] != 0);
                                            if (t414) {
                                                goto gm_lb81;
                                            }
                                            gm_l75 = ((uint8_t)1);
                                            goto gm_lb80;
                                        }
gm_lb81:;
                                        {
                                            gm_l75 = ((uint8_t)0);
                                            goto gm_lb80;
                                        }
gm_lb82:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 111, 12);
                                    }
gm_lb80:;
                                    uint8_t t415 = gm_l75;
                                    if (!t415) {
                                        goto gm_lb79;
                                    }
                                    {
                                        {
                                            uint8_t t416 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l62) + 48)) != 0);
                                            if (t416) {
                                                goto gm_lb84;
                                            }
                                            gm_l76 = ((uint8_t)1);
                                            goto gm_lb83;
                                        }
gm_lb84:;
                                        {
                                            gm_l76 = ((uint8_t)0);
                                            goto gm_lb83;
                                        }
gm_lb85:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 111, 30);
                                    }
gm_lb83:;
                                    uint8_t t417 = gm_l76;
                                    if (!t417) {
                                        goto gm_lb79;
                                    }
                                    void * t418 = F.l0;
                                    void * t419 = gm_l2;
                                    void * t420 = (void *)((uint8_t *)&gm_l20);
                                    void * t421 = (void *)((uint8_t *)&F.l62);
                                    void * t422 = (void *)((uint8_t *)&gm_l18);
                                    gm_b0_1 t423 = gm_f_missing_decl_clause_9p74ovr_sso7d0d((void *)NULL, cx, NULL, t418, t419, t420, t421, t422);
                                    if (gm_unw.kind) {
                                        goto gm_ll391;
                                    }
                                    goto gm_lb73;
                                }
gm_lb79:;
                            }
gm_lb78:;
                            {
                                void * t424 = F.l0;
                                void * t425 = (void *)((uint8_t *)&gm_l20);
                                void * t426 = (void *)((uint8_t *)&F.l62);
                                gm_f_clause_signature_9v4rkv8_sso7d0d((void *)&gm_l65, (void *)NULL, cx, NULL, t424, t425, t426);
                                if (gm_unw.kind) {
                                    goto gm_ll391;
                                }
                            }
                            {
                                gm_trqfvmjtt4sij t427;
                                gm_f_list_af74s0q_sso7d0d((void *)&t427, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll391;
                                }
                                F.l66 = t427;
                            }
                            void * t428 = (void *)((uint8_t *)&F.l66);
                            gm_b16_8 t429 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                            gm_b16_8 t430 = GM_LD(gm_b16_8, ((uint8_t *)&t429));
                            gm_b0_1 t431 = gm_f_extend_vi643oe_sso7d0d((void *)NULL, cx, NULL, t428, t430);
                            if (gm_unw.kind) {
                                goto gm_ll391;
                            }
                            {
                                void * t432 = (void *)((uint8_t *)&F.l66);
                                gm_b16_8 t433;
                                GM_ST(void *, (uint8_t *)&t433, (void *)(gm_sho5nuaja1vvf));
                                GM_ST(uintptr_t, (uint8_t *)&t433 + 8, (uintptr_t)(4));
                                gm_t88rcucg1b7uk t434 = gm_l17;
                                void * t435 = gm_l2;
                                void * t436 = GM_LD(void *, (((uint8_t *)t435) + 32));
                                gm_tl874t2atnlh3 t437 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t436) + 80));
                                gm_t9805qtonbsag t438;
                                memset(&t438, 0, sizeof t438);
                                gm_t5v0c8ia6a5mo t439;
                                GM_ST(uint8_t, (uint8_t *)&t439 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&t439 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&t439 + 52, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t439 + 0), t433);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t439 + 16), t434);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t439 + 20), t437);
                                GM_ST(void *, ((uint8_t *)&t439 + 32), ((void *)0));
                                GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t439 + 40), t438);
                                GM_ST(uint8_t, ((uint8_t *)&t439 + 48), ((uint8_t)0));
                                gm_b0_1 t440 = gm_f_push_o8u01sh_sso7d0d((void *)NULL, cx, NULL, t432, &t439);
                                if (gm_unw.kind) {
                                    goto gm_ll391;
                                }
                            }
                            void * t441 = (void *)((uint8_t *)&F.l66);
                            gm_b16_8 t442 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l65));
                            gm_b16_8 t443 = GM_LD(gm_b16_8, ((uint8_t *)&t442));
                            gm_b0_1 t444 = gm_f_extend_vi643oe_sso7d0d((void *)NULL, cx, NULL, t441, t443);
                            if (gm_unw.kind) {
                                goto gm_ll391;
                            }
                            {
                                {
                                    uint8_t t445 = (uint8_t)((((uint8_t *)&gm_l63))[8] != 0);
                                    if (!t445) {
                                        goto gm_lb87;
                                    }
                                    uint64_t t446 = GM_LD(uint64_t, ((uint8_t *)&gm_l63));
                                    gm_l67 = t446;
                                    void * t447 = gm_l2;
                                    void * t448 = GM_LD(void *, (((uint8_t *)t447) + 64));
                                    uint64_t t449 = GM_LD(uint64_t, ((((uint8_t *)t447) + 64) + 8));
                                    uint64_t t450 = gm_l67;
                                    if ((uintptr_t)t450 >= (uintptr_t)(t449)) gm_trap_index((uintptr_t)t450, t449, gm_srcgr2mvgis129a, 121, 33);
                                    gm_tl874t2atnlh3 t451 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t448) + (uintptr_t)t450 * 72) + 56));
                                    gm_l68 = t451;
                                    goto gm_lb86;
                                }
gm_lb87:;
                                void * t452 = gm_l2;
                                gm_tl874t2atnlh3 t453 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t452) + 80));
                                gm_l68 = t453;
                            }
gm_lb86:;
                            void * t454 = F.l0;
                            gm_b16_8 t455 = GM_LD(gm_b16_8, ((uint8_t *)&F.l62));
                            gm_tl874t2atnlh3 t456 = gm_l68;
                            uint64_t t457 = gm_l1;
                            gm_b16_8 t458 = GM_LD(gm_b16_8, ((uint8_t *)&F.l66));
                            gm_t88rcucg1b7uk t459 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l65) + 16));
                            gm_tnpifv20irnph t460 = gm_l18;
                            gm_t9qkh0rsooc8d t461;
                            GM_ST(uint8_t, ((uint8_t *)&t461 + 0), ((uint8_t)2ULL));
                            uint32_t t462 = gm_f_new_nested_fn_r5u4ioo_sso7d0d((void *)NULL, cx, NULL, t454, t461, t455, t456, t457, t458, t459, t460);
                            if (gm_unw.kind) {
                                goto gm_ll391;
                            }
                            gm_l69 = t462;
                            void * t463 = F.l0;
                            void * t464 = GM_LD(void *, (((uint8_t *)t463) + 440));
                            uint64_t t465 = GM_LD(uint64_t, ((((uint8_t *)t463) + 440) + 8));
                            uint32_t t466 = gm_l69;
                            if ((uintptr_t)t466 >= (uintptr_t)(t465)) gm_trap_index((uintptr_t)t466, t465, gm_srcgr2mvgis129a, 124, 9);
                            gm_b16_8 t467 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                            GM_ST(gm_b16_8, ((((uint8_t *)t464) + (uintptr_t)t466 * 200) + 80), t467);
                            void * t468 = (void *)((uint8_t *)&F.l58);
                            uint32_t t469 = gm_l69;
                            gm_b0_1 t470 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t468, t469);
                            if (gm_unw.kind) {
                                goto gm_ll391;
                            }
                            {
                                {
                                    uint8_t t471 = (uint8_t)((((uint8_t *)&gm_l63))[8] != 0);
                                    if (!t471) {
                                        goto gm_lb89;
                                    }
                                    uint64_t t472 = GM_LD(uint64_t, ((uint8_t *)&gm_l63));
                                    gm_l70 = t472;
                                    {
                                        void * t473 = F.l0;
                                        void * t474 = (void *)(((uint8_t *)t473) + 776);
                                        uint64_t t475 = gm_l1;
                                        void * t476 = gm_l2;
                                        void * t477 = GM_LD(void *, (((uint8_t *)t476) + 64));
                                        uint64_t t478 = GM_LD(uint64_t, ((((uint8_t *)t476) + 64) + 8));
                                        uint64_t t479 = gm_l70;
                                        if ((uintptr_t)t479 >= (uintptr_t)(t478)) gm_trap_index((uintptr_t)t479, t478, gm_srcgr2mvgis129a, 127, 80);
                                        void * t480 = (void *)(((uint8_t *)t477) + (uintptr_t)t479 * 72);
                                        gm_taordiq61jj46 t481;
                                        memset(&t481, 0, sizeof t481);
                                        uint32_t t482 = gm_l69;
                                        gm_t9qkh0rsooc8d t483 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l62) + 16));
                                        gm_tiilmfd16v3fc t484 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l20));
                                        gm_t0aj6h9h7p3om t485;
                                        GM_ST(uint8_t, (uint8_t *)&t485 + 45, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t485 + 46, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t485 + 0), t475);
                                        GM_ST(void *, ((uint8_t *)&t485 + 8), t480);
                                        GM_ST(gm_taordiq61jj46, ((uint8_t *)&t485 + 16), t481);
                                        GM_ST(uint32_t, ((uint8_t *)&t485 + 40), t482);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t485 + 44), t483);
                                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t485 + 48), t484);
                                        gm_b0_1 t486 = gm_f_push_qkkb0em_sso7d0d((void *)NULL, cx, NULL, t474, &t485);
                                        if (gm_unw.kind) {
                                            goto gm_ll391;
                                        }
                                    }
                                    goto gm_lb88;
                                }
gm_lb89:;
                                {
                                    {
                                        uint8_t t487 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l62) + 48)) != 0);
                                        if (!t487) {
                                            goto gm_lb91;
                                        }
                                        void * t488 = GM_LD(void *, (((uint8_t *)&F.l62) + 48));
                                        gm_l71 = t488;
                                        {
                                            void * t489 = F.l0;
                                            void * t490 = (void *)(((uint8_t *)t489) + 776);
                                            uint64_t t491 = gm_l1;
                                            void * t492 = gm_l71;
                                            uint64_t t493 = GM_LD(uint64_t, (((uint8_t *)&F.l31) + 16));
                                            gm_ttf6i6v1da8cm t494;
                                            GM_ST(void *, ((uint8_t *)&t494 + 0), t492);
                                            GM_ST(uint64_t, ((uint8_t *)&t494 + 8), t493);
                                            gm_taordiq61jj46 t495;
                                            GM_ST(uint8_t, (uint8_t *)&t495 + 17, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t495 + 18, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t495 + 20, 0);
                                            GM_ST(gm_ttf6i6v1da8cm, ((uint8_t *)&t495), t494);
                                            ((uint8_t *)&t495)[16] = 1;
                                            uint32_t t496 = gm_l69;
                                            gm_t9qkh0rsooc8d t497 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l62) + 16));
                                            gm_tiilmfd16v3fc t498 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l20));
                                            gm_t0aj6h9h7p3om t499;
                                            GM_ST(uint8_t, (uint8_t *)&t499 + 45, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t499 + 46, 0);
                                            GM_ST(uint64_t, ((uint8_t *)&t499 + 0), t491);
                                            GM_ST(void *, ((uint8_t *)&t499 + 8), ((void *)0));
                                            GM_ST(gm_taordiq61jj46, ((uint8_t *)&t499 + 16), t495);
                                            GM_ST(uint32_t, ((uint8_t *)&t499 + 40), t496);
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t499 + 44), t497);
                                            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t499 + 48), t498);
                                            gm_b0_1 t500 = gm_f_push_qkkb0em_sso7d0d((void *)NULL, cx, NULL, t490, &t499);
                                            if (gm_unw.kind) {
                                                goto gm_ll391;
                                            }
                                        }
                                        goto gm_lb90;
                                    }
gm_lb91:;
                                }
gm_lb90:;
                            }
gm_lb88:;
                            goto gm_lb74;
                        }
gm_lb75:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 108, 5);
                    }
gm_lb74:;
                }
gm_lb73:;
                uint64_t t501 = gm_l61;
                uint64_t t502 = (uint64_t)((uint64_t)t501 + (uint64_t)((uint64_t)1ULL));
                gm_l61 = t502;
            }
        }
        goto gm_ls503;
gm_ll391:;
        if (gm_unw.frame == &F.h && gm_unw.label == 11) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb71; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb73; }
        }
        goto gm_lad;
gm_ls503:;
gm_lb71:;
    }
    {
        uint64_t t504 = GM_LD(uint64_t, (((uint8_t *)&F.l21) + 8));
        uint8_t t505 = ((t504 == ((uint64_t)0ULL)));
        if (t505) {
            void * t506 = F.l0;
            void * t507 = (void *)(((uint8_t *)t506) + 640);
            gm_t88rcucg1b7uk t508 = gm_l17;
            gm_tnpifv20irnph t509 = gm_l18;
            gm_b16_8 t510 = GM_LD(gm_b16_8, ((uint8_t *)&F.l58));
            uint8_t t511 = gm_l59;
            gm_tiilmfd16v3fc t512 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l20));
            gm_tme3qhp89m2de t513;
            GM_ST(uint32_t, (uint8_t *)&t513 + 28, 0);
            GM_ST(uint8_t, (uint8_t *)&t513 + 65, 0);
            GM_ST(uint16_t, (uint8_t *)&t513 + 66, 0);
            GM_ST(uint32_t, (uint8_t *)&t513 + 68, 0);
            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t513 + 0), t512);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t513 + 24), t508);
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t513 + 32), t509);
            GM_ST(gm_b16_8, ((uint8_t *)&t513 + 48), t510);
            GM_ST(uint8_t, ((uint8_t *)&t513 + 64), t511);
            gm_b0_1 t514 = gm_f_push_mi6l2kj_sso7d0d((void *)NULL, cx, NULL, t507, &t513);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t515 = F.l0;
            void * t516 = (void *)(((uint8_t *)t515) + 688);
            gm_b16_8 t517 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
            gm_t88rcucg1b7uk t518 = gm_l17;
            gm_tnpifv20irnph t519 = gm_l18;
            gm_b16_8 t520 = GM_LD(gm_b16_8, ((uint8_t *)&F.l58));
            uint8_t t521 = gm_l59;
            void * t522 = gm_l2;
            gm_tl874t2atnlh3 t523 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t522) + 80));
            gm_tiilmfd16v3fc t524 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l20));
            gm_tcma96a9cuhj7 t525;
            GM_ST(uint32_t, (uint8_t *)&t525 + 44, 0);
            GM_ST(uint8_t, (uint8_t *)&t525 + 81, 0);
            GM_ST(uint16_t, (uint8_t *)&t525 + 82, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t525 + 0), t517);
            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t525 + 16), t524);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t525 + 40), t518);
            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t525 + 48), t519);
            GM_ST(gm_b16_8, ((uint8_t *)&t525 + 64), t520);
            GM_ST(uint8_t, ((uint8_t *)&t525 + 80), t521);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t525 + 84), t523);
            gm_b0_1 t526 = gm_f_push_9gv7k4m_sso7d0d((void *)NULL, cx, NULL, t516, &t525);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_declare_handlers_c3ac89r(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_declare_handlers_c3ac89r F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* i */
    void * gm_l5; /* h */
    GM_STACK_CHECK(&F, 196u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t9 = gm_l0;
    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t9) + 680));
    if (t10) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t11 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t11) + 680), ((uint8_t)1));
    gm_l2 = ((uint64_t)0ULL);
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t13) + 280) + 8));
    gm_l1 = t14;
    {
        for (;;) {
            uint64_t t15 = gm_l2;
            uint64_t t16 = gm_l1;
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t18 = gm_l2;
                        gm_l3 = t18;
                        void * t19 = gm_l0;
                        void * t20 = GM_LD(void *, ((uint8_t *)t19));
                        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 280));
                        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 280) + 8));
                        uint64_t t23 = gm_l3;
                        if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcgr2mvgis129a, 12, 14);
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t21) + (uintptr_t)t23 * 168), 168);
                        {
                            {
                                uint8_t t24 = GM_LD(uint8_t, (((((uint8_t *)&F.l4) + 8) + 64) + 0));
                                uint8_t t25 = (uint8_t)(t24 == ((uint8_t)2ULL));
                                if (!t25) {
                                    goto gm_lb7;
                                }
                                void * t26 = GM_LD(void *, (((((uint8_t *)&F.l4) + 8) + 64) + 8));
                                gm_l5 = t26;
                                void * t27 = gm_l0;
                                uint64_t t28 = GM_LD(uint64_t, ((uint8_t *)&F.l4));
                                void * t29 = gm_l5;
                                gm_b0_1 t30 = gm_f_declare_handler_gd3gpcg((void *)NULL, cx, NULL, t27, t28, t29);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 11, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t31 = gm_l2;
            uint64_t t32 = (uint64_t)((uint64_t)t31 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t32;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_declare_handlers_c3ac89r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_declare_handlers_c3ac89r F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* i */
    void * gm_l5; /* h */
    GM_STACK_CHECK(&F, 196u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t9 = gm_l0;
    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t9) + 680));
    if (t10) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t11 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t11) + 680), ((uint8_t)1));
    gm_l2 = ((uint64_t)0ULL);
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t13) + 280) + 8));
    gm_l1 = t14;
    {
        for (;;) {
            uint64_t t15 = gm_l2;
            uint64_t t16 = gm_l1;
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t18 = gm_l2;
                        gm_l3 = t18;
                        void * t19 = gm_l0;
                        void * t20 = GM_LD(void *, ((uint8_t *)t19));
                        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 280));
                        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 280) + 8));
                        uint64_t t23 = gm_l3;
                        if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcgr2mvgis129a, 12, 14);
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t21) + (uintptr_t)t23 * 168), 168);
                        {
                            {
                                uint8_t t24 = GM_LD(uint8_t, (((((uint8_t *)&F.l4) + 8) + 64) + 0));
                                uint8_t t25 = (uint8_t)(t24 == ((uint8_t)2ULL));
                                if (!t25) {
                                    goto gm_lb7;
                                }
                                void * t26 = GM_LD(void *, (((((uint8_t *)&F.l4) + 8) + 64) + 8));
                                gm_l5 = t26;
                                void * t27 = gm_l0;
                                uint64_t t28 = GM_LD(uint64_t, ((uint8_t *)&F.l4));
                                void * t29 = gm_l5;
                                gm_b0_1 t30 = gm_f_declare_handler_gd3gpcg_sso7d0d((void *)NULL, cx, NULL, t27, t28, t29);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 11, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t31 = gm_l2;
            uint64_t t32 = (uint64_t)((uint64_t)t31 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t32;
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ghsfpgh(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) void gm_f_handler_template_args_dlm07kb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_handler_template_args_dlm07kb F;
    void * gm_l0; /* s */
    void * gm_l1; /* tpl */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* p */
    GM_STACK_CHECK(&F, 334u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t88rcucg1b7uk gm_l8;
    gm_tkn42u7na3t81 gm_l9;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_oalq03d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    void * t8 = gm_l0;
    void * t9 = gm_l1;
    gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t9) + 40));
    gm_t88rcucg1b7uk t11 = gm_l2;
    void * t12 = (void *)((uint8_t *)&F.l3);
    gm_b0_1 t13 = gm_f_match_params_6vndkud((void *)NULL, cx, NULL, t8, t10, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_nof7vfj((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t14;
    }
    void * t15 = gm_l1;
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)t15));
    gm_l5 = t16;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t17 = gm_l6;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t22 = gm_l6;
                {
                    {
                        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)t20) + (uintptr_t)t22 * 4));
                        gm_l7 = t23;
                        void * t24 = (void *)((uint8_t *)&F.l4);
                        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
                        uint32_t t27 = gm_l7;
                        gm_tkn42u7na3t81 t28 = gm_f_bound_to_5c11t0h(t26, t27);
                        gm_l9 = t28;
                        uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
                        if (t29) {
                            gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l9));
                            gm_l8 = t30;
                        } else {
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
                        gm_t88rcucg1b7uk t31 = gm_l8;
                        gm_b0_1 t32 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t24, t31);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 169, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t33 = gm_l6;
            uint64_t t34 = (uint64_t)((uint64_t)t33 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t34;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t35);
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
inline __attribute__((aligned(4))) void gm_f_handler_template_args_dlm07kb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_handler_template_args_dlm07kb F;
    void * gm_l0; /* s */
    void * gm_l1; /* tpl */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* p */
    GM_STACK_CHECK(&F, 334u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t88rcucg1b7uk gm_l8;
    gm_tkn42u7na3t81 gm_l9;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_oalq03d_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    void * t8 = gm_l0;
    void * t9 = gm_l1;
    gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t9) + 40));
    gm_t88rcucg1b7uk t11 = gm_l2;
    void * t12 = (void *)((uint8_t *)&F.l3);
    gm_b0_1 t13 = gm_f_match_params_6vndkud_sso7d0d((void *)NULL, cx, NULL, t8, t10, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_nof7vfj_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t14;
    }
    void * t15 = gm_l1;
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)t15));
    gm_l5 = t16;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t17 = gm_l6;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t22 = gm_l6;
                {
                    {
                        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)t20) + (uintptr_t)t22 * 4));
                        gm_l7 = t23;
                        void * t24 = (void *)((uint8_t *)&F.l4);
                        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
                        uint32_t t27 = gm_l7;
                        gm_tkn42u7na3t81 t28 = gm_f_bound_to_5c11t0h(t26, t27);
                        gm_l9 = t28;
                        uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
                        if (t29) {
                            gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l9));
                            gm_l8 = t30;
                        } else {
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
                        gm_t88rcucg1b7uk t31 = gm_l8;
                        gm_b0_1 t32 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t24, t31);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 169, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t33 = gm_l6;
            uint64_t t34 = (uint64_t)((uint64_t)t33 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t34;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t35);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_handlers_of_type_5gareb4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_handlers_of_type_5gareb4 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* k */
    gm_b16_8 gm_l11; /* args */
    gm_b16_8 gm_l12; /* map */
    uint8_t gm_l13; /* repeated */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint32_t gm_l16; /* d */
    gm_t9805qtonbsag gm_l17; /* found */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_tm9oc6v1he136 gm_l20; /* inst */
    uint8_t gm_l21; /* same */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    gm_t88rcucg1b7uk gm_l25; /* a */
    uint32_t gm_l26; /* d */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint32_t gm_l30; /* c */
    uint32_t gm_l31; /* id */
    GM_STACK_CHECK(&F, 1915u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tm46du7fjnkr8 gm_l32;
    gm_th2lqbo77pvsc gm_l33;
    gm_tlcm4lvu3g1a8 gm_l34;
    {
        void * t36 = gm_l0;
        gm_b0_1 t37 = gm_f_declare_handlers_c3ac89r((void *)NULL, cx, NULL, t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t38;
        gm_f_list_go2qg0b((void *)&t38, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t38;
        void * t39 = gm_l0;
        gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)t39) + 640));
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
        gm_l3 = t41;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t42 = gm_l4;
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t44 = (t42 < t43);
                if (!t44) {
                    goto gm_lb1;
                }
                {
                    {
                        uint64_t t45 = gm_l4;
                        void * t46 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t48 = gm_l4;
                        gm_tme3qhp89m2de t49 = GM_LD(gm_tme3qhp89m2de, (((uint8_t *)t46) + (uintptr_t)t48 * 72));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l32 + 0), t45);
                        GM_ST(gm_tme3qhp89m2de, ((uint8_t *)&gm_l32 + 8), t49);
                    }
                    {
                        {
                            uint64_t t50 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                            gm_l5 = t50;
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l32) + 8), 72);
                            gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 24));
                            gm_t88rcucg1b7uk t52 = gm_l1;
                            uint8_t t53 = (gm_eq9m6mvtmgde(((uint8_t *)&t51), ((uint8_t *)&t52)));
                            if (t53) {
                                void * t54 = (void *)((uint8_t *)&F.l2);
                                uint64_t t55 = gm_l5;
                                if (!((uint64_t)(t55) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr2mvgis129a, 359, 37);
                                uint32_t t56 = (uint32_t)t55;
                                gm_b0_1 t57 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t54, t56);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 358, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t58 = gm_l4;
                uint64_t t59 = (uint64_t)((uint64_t)t58 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t59;
            }
        }
gm_lb1:;
        gm_l8 = ((uint64_t)0ULL);
        void * t60 = gm_l0;
        uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t60) + 688) + 8));
        gm_l7 = t61;
        {
            for (;;) {
                uint64_t t62 = gm_l8;
                uint64_t t63 = gm_l7;
                uint8_t t64 = (t62 < t63);
                if (!t64) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t65 = gm_l8;
                            gm_l9 = t65;
                            {
                                void * t66 = gm_l0;
                                void * t67 = GM_LD(void *, (((uint8_t *)t66) + 688));
                                uint64_t t68 = GM_LD(uint64_t, ((((uint8_t *)t66) + 688) + 8));
                                uint64_t t69 = gm_l9;
                                if ((uintptr_t)t69 >= (uintptr_t)(t68)) gm_trap_index((uintptr_t)t69, t68, gm_srcgr2mvgis129a, 362, 16);
                                memmove(((uint8_t *)&F.l10), (((uint8_t *)t67) + (uintptr_t)t69 * 96), 96);
                            }
                            {
                                void * t70 = gm_l0;
                                void * t71 = (void *)((uint8_t *)&F.l10);
                                gm_t88rcucg1b7uk t72 = gm_l1;
                                gm_f_handler_template_args_dlm07kb((void *)&gm_l33, (void *)NULL, cx, NULL, t70, t71, t72);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t73 = (uint8_t)((((uint8_t *)&gm_l33))[16] != 0);
                            if (t73) {
                                gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l33));
                                gm_l11 = t74;
                            } else {
                                goto gm_lb8;
                            }
                            void * t75 = (void *)((uint8_t *)&F.l10);
                            gm_b16_8 t76 = gm_l11;
                            gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
                            gm_b16_8 t78 = gm_f_template_map_lfm02i0((void *)NULL, cx, NULL, t75, t77);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l12 = t78;
                            void * t79 = gm_l0;
                            gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 40));
                            gm_b16_8 t81 = gm_l12;
                            gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
                            gm_t88rcucg1b7uk t83 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t79, t80, t82);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t84 = gm_l1;
                            uint8_t t85 = (!gm_eq9m6mvtmgde(((uint8_t *)&t83), ((uint8_t *)&t84)));
                            if (t85) {
                                goto gm_lb8;
                            }
                            gm_l13 = ((uint8_t)0);
                            gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
                            gm_l14 = t86;
                            gm_l15 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t87 = gm_l15;
                                    uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint8_t t89 = (t87 < t88);
                                    if (!t89) {
                                        goto gm_lb11;
                                    }
                                    {
                                        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint64_t t92 = gm_l15;
                                        {
                                            {
                                                uint32_t t93 = GM_LD(uint32_t, (((uint8_t *)t90) + (uintptr_t)t92 * 4));
                                                gm_l16 = t93;
                                                void * t94 = gm_l0;
                                                void * t95 = GM_LD(void *, (((uint8_t *)t94) + 640));
                                                uint64_t t96 = GM_LD(uint64_t, ((((uint8_t *)t94) + 640) + 8));
                                                uint32_t t97 = gm_l16;
                                                if ((uintptr_t)t97 >= (uintptr_t)(t96)) gm_trap_index((uintptr_t)t97, t96, gm_srcgr2mvgis129a, 369, 16);
                                                uint32_t t98 = GM_LD(uint32_t, (((uint8_t *)t95) + (uintptr_t)t97 * 72));
                                                uint32_t t99 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                                                uint8_t t100 = ((t98 == t99));
                                                if (t100) {
                                                    gm_l13 = ((uint8_t)1);
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 368, 9);
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint64_t t101 = gm_l15;
                                    uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
                                    gm_l15 = t102;
                                }
                            }
gm_lb11:;
                            uint8_t t103 = gm_l13;
                            if (t103) {
                                goto gm_lb8;
                            }
                            gm_t9805qtonbsag t104;
                            memset(&t104, 0, sizeof t104);
                            gm_l17 = t104;
                            void * t105 = gm_l0;
                            gm_b16_8 t106 = GM_LD(gm_b16_8, (((uint8_t *)t105) + 728));
                            gm_l18 = t106;
                            gm_l19 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t107 = gm_l19;
                                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                    uint8_t t109 = (t107 < t108);
                                    if (!t109) {
                                        goto gm_lb16;
                                    }
                                    {
                                        void * t110 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                        uint64_t t112 = gm_l19;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l20), (((uint8_t *)t110) + (uintptr_t)t112 * 32), 32);
                                                {
                                                    {
                                                        uint64_t t113 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
                                                        uint64_t t114 = gm_l9;
                                                        uint8_t t115 = ((t113 == t114));
                                                        if (!t115) {
                                                            goto gm_lb22;
                                                        }
                                                        uint64_t t116 = GM_LD(uint64_t, ((((uint8_t *)&gm_l20) + 8) + 8));
                                                        uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                        uint8_t t118 = ((t116 == t117));
                                                        if (!t118) {
                                                            goto gm_lb22;
                                                        }
                                                        gm_l21 = ((uint8_t)1);
                                                        gm_b16_8 t119 = gm_l11;
                                                        gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
                                                        gm_l22 = t120;
                                                        gm_l23 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t121 = gm_l23;
                                                                uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                uint8_t t123 = (t121 < t122);
                                                                if (!t123) {
                                                                    goto gm_lb23;
                                                                }
                                                                {
                                                                    uint64_t t124 = gm_l23;
                                                                    void * t125 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                                    uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                    uint64_t t127 = gm_l23;
                                                                    gm_t88rcucg1b7uk t128 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t125) + (uintptr_t)t127 * 4));
                                                                    gm_tlcm4lvu3g1a8 t129;
                                                                    GM_ST(uint32_t, (uint8_t *)&t129 + 12, 0);
                                                                    GM_ST(uint64_t, ((uint8_t *)&t129 + 0), t124);
                                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t129 + 8), t128);
                                                                    gm_l34 = t129;
                                                                    {
                                                                        {
                                                                            uint64_t t130 = GM_LD(uint64_t, ((uint8_t *)&gm_l34));
                                                                            gm_l24 = t130;
                                                                            gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l34) + 8));
                                                                            gm_l25 = t131;
                                                                            void * t132 = GM_LD(void *, (((uint8_t *)&gm_l20) + 8));
                                                                            uint64_t t133 = GM_LD(uint64_t, ((((uint8_t *)&gm_l20) + 8) + 8));
                                                                            uint64_t t134 = gm_l24;
                                                                            if ((uintptr_t)t134 >= (uintptr_t)(t133)) gm_trap_index((uintptr_t)t134, t133, gm_srcgr2mvgis129a, 377, 24);
                                                                            gm_t88rcucg1b7uk t135 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t132) + (uintptr_t)t134 * 4));
                                                                            gm_t88rcucg1b7uk t136 = gm_l25;
                                                                            uint8_t t137 = (!gm_eq9m6mvtmgde(((uint8_t *)&t135), ((uint8_t *)&t136)));
                                                                            if (t137) {
                                                                                gm_l21 = ((uint8_t)0);
                                                                            }
                                                                            goto gm_lb26;
                                                                        }
gm_lb27:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 376, 17);
                                                                    }
gm_lb26:;
                                                                }
gm_lb25:;
                                                                uint64_t t138 = gm_l23;
                                                                uint64_t t139 = (uint64_t)((uint64_t)t138 + (uint64_t)((uint64_t)1ULL));
                                                                gm_l23 = t139;
                                                            }
                                                        }
gm_lb23:;
                                                        uint8_t t140 = gm_l21;
                                                        if (t140) {
                                                            uint32_t t141 = GM_LD(uint32_t, (((uint8_t *)&gm_l20) + 24));
                                                            gm_t9805qtonbsag t142;
                                                            GM_ST(uint8_t, (uint8_t *)&t142 + 5, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t142 + 6, 0);
                                                            GM_ST(uint32_t, ((uint8_t *)&t142), t141);
                                                            ((uint8_t *)&t142)[4] = 1;
                                                            gm_l17 = t142;
                                                        }
                                                        goto gm_lb21;
                                                    }
gm_lb22:;
                                                }
gm_lb21:;
                                                goto gm_lb19;
                                            }
gm_lb20:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 373, 9);
                                        }
gm_lb19:;
                                    }
gm_lb18:;
                                    uint64_t t143 = gm_l19;
                                    uint64_t t144 = (uint64_t)((uint64_t)t143 + (uint64_t)((uint64_t)1ULL));
                                    gm_l19 = t144;
                                }
                            }
gm_lb16:;
                            {
                                {
                                    uint8_t t145 = (uint8_t)((((uint8_t *)&gm_l17))[4] != 0);
                                    if (!t145) {
                                        goto gm_lb29;
                                    }
                                    uint32_t t146 = GM_LD(uint32_t, ((uint8_t *)&gm_l17));
                                    gm_l26 = t146;
                                    void * t147 = (void *)((uint8_t *)&F.l2);
                                    uint32_t t148 = gm_l26;
                                    gm_b0_1 t149 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t147, t148);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb8;
                                }
gm_lb29:;
                            }
gm_lb28:;
                            {
                                gm_trqfvmjtt4sij t150;
                                gm_f_list_go2qg0b((void *)&t150, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l27 = t150;
                            }
                            gm_b16_8 t151 = GM_LD(gm_b16_8, (((uint8_t *)&F.l10) + 64));
                            gm_l28 = t151;
                            gm_l29 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t152 = gm_l29;
                                    uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                    uint8_t t154 = (t152 < t153);
                                    if (!t154) {
                                        goto gm_lb30;
                                    }
                                    {
                                        void * t155 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                        uint64_t t156 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                        uint64_t t157 = gm_l29;
                                        {
                                            {
                                                uint32_t t158 = GM_LD(uint32_t, (((uint8_t *)t155) + (uintptr_t)t157 * 4));
                                                gm_l30 = t158;
                                                void * t159 = (void *)((uint8_t *)&F.l27);
                                                void * t160 = gm_l0;
                                                uint32_t t161 = gm_l30;
                                                gm_b16_8 t162 = gm_l11;
                                                gm_b16_8 t163 = GM_LD(gm_b16_8, ((uint8_t *)&t162));
                                                gm_tl874t2atnlh3 t164 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l10) + 84));
                                                uint32_t t165 = gm_f_instantiate_35r5pb2((void *)NULL, cx, NULL, t160, t161, t163, t164);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b0_1 t166 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t159, t165);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb33;
                                            }
gm_lb34:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 387, 9);
                                        }
gm_lb33:;
                                    }
gm_lb32:;
                                    uint64_t t167 = gm_l29;
                                    uint64_t t168 = (uint64_t)((uint64_t)t167 + (uint64_t)((uint64_t)1ULL));
                                    gm_l29 = t168;
                                }
                            }
gm_lb30:;
                            void * t169 = gm_l0;
                            uint64_t t170 = GM_LD(uint64_t, ((((uint8_t *)t169) + 640) + 8));
                            if (!((uint64_t)(t170) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr2mvgis129a, 388, 15);
                            uint32_t t171 = (uint32_t)t170;
                            gm_l31 = t171;
                            {
                                void * t172 = gm_l0;
                                void * t173 = (void *)(((uint8_t *)t172) + 640);
                                void * t174 = gm_l0;
                                void * t175 = (void *)(((uint8_t *)&F.l10) + 16);
                                gm_b16_8 t176 = gm_l12;
                                gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
                                gm_tiilmfd16v3fc t178;
                                gm_f_subst_eref_kf9o1q5((void *)&t178, (void *)NULL, cx, NULL, t174, t175, t177);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t88rcucg1b7uk t179 = gm_l1;
                                void * t180 = gm_l0;
                                void * t181 = (void *)(((uint8_t *)&F.l10) + 48);
                                gm_b16_8 t182 = gm_l12;
                                gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&t182));
                                gm_tnpifv20irnph t184 = gm_f_subst_effects_jnlbu5m((void *)NULL, cx, NULL, t180, t181, t183);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
                                uint8_t t186 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 80));
                                gm_tme3qhp89m2de t187;
                                GM_ST(uint32_t, (uint8_t *)&t187 + 28, 0);
                                GM_ST(uint8_t, (uint8_t *)&t187 + 65, 0);
                                GM_ST(uint16_t, (uint8_t *)&t187 + 66, 0);
                                GM_ST(uint32_t, (uint8_t *)&t187 + 68, 0);
                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t187 + 0), t178);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t187 + 24), t179);
                                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t187 + 32), t184);
                                GM_ST(gm_b16_8, ((uint8_t *)&t187 + 48), t185);
                                GM_ST(uint8_t, ((uint8_t *)&t187 + 64), t186);
                                gm_b0_1 t188 = gm_f_push_mi6l2kj((void *)NULL, cx, NULL, t173, &t187);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t189 = gm_l0;
                                void * t190 = (void *)(((uint8_t *)t189) + 728);
                                uint64_t t191 = gm_l9;
                                gm_b16_8 t192 = gm_l11;
                                gm_b16_8 t193 = GM_LD(gm_b16_8, ((uint8_t *)&t192));
                                uint32_t t194 = gm_l31;
                                gm_tm9oc6v1he136 t195;
                                GM_ST(uint32_t, (uint8_t *)&t195 + 28, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t195 + 0), t191);
                                GM_ST(gm_b16_8, ((uint8_t *)&t195 + 8), t193);
                                GM_ST(uint32_t, ((uint8_t *)&t195 + 24), t194);
                                gm_b0_1 t196 = gm_f_push_b9c0fdf((void *)NULL, cx, NULL, t190, &t195);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t197 = (void *)((uint8_t *)&F.l2);
                            uint32_t t198 = gm_l31;
                            gm_b0_1 t199 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t197, t198);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 361, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t200 = gm_l8;
                uint64_t t201 = (uint64_t)((uint64_t)t200 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t201;
            }
        }
gm_lb6:;
    }
    {
        gm_b16_8 t202 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        F.ret = t202;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_handlers_of_type_5gareb4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_handlers_of_type_5gareb4 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* k */
    gm_b16_8 gm_l11; /* args */
    gm_b16_8 gm_l12; /* map */
    uint8_t gm_l13; /* repeated */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint32_t gm_l16; /* d */
    gm_t9805qtonbsag gm_l17; /* found */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_tm9oc6v1he136 gm_l20; /* inst */
    uint8_t gm_l21; /* same */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    gm_t88rcucg1b7uk gm_l25; /* a */
    uint32_t gm_l26; /* d */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint32_t gm_l30; /* c */
    uint32_t gm_l31; /* id */
    GM_STACK_CHECK(&F, 1915u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tm46du7fjnkr8 gm_l32;
    gm_th2lqbo77pvsc gm_l33;
    gm_tlcm4lvu3g1a8 gm_l34;
    {
        void * t36 = gm_l0;
        gm_b0_1 t37 = gm_f_declare_handlers_c3ac89r_sso7d0d((void *)NULL, cx, NULL, t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t38;
        gm_f_list_go2qg0b_sso7d0d((void *)&t38, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t38;
        void * t39 = gm_l0;
        gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)t39) + 640));
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
        gm_l3 = t41;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t42 = gm_l4;
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t44 = (t42 < t43);
                if (!t44) {
                    goto gm_lb1;
                }
                {
                    {
                        uint64_t t45 = gm_l4;
                        void * t46 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t48 = gm_l4;
                        gm_tme3qhp89m2de t49 = GM_LD(gm_tme3qhp89m2de, (((uint8_t *)t46) + (uintptr_t)t48 * 72));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l32 + 0), t45);
                        GM_ST(gm_tme3qhp89m2de, ((uint8_t *)&gm_l32 + 8), t49);
                    }
                    {
                        {
                            uint64_t t50 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                            gm_l5 = t50;
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l32) + 8), 72);
                            gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 24));
                            gm_t88rcucg1b7uk t52 = gm_l1;
                            uint8_t t53 = (gm_eq9m6mvtmgde(((uint8_t *)&t51), ((uint8_t *)&t52)));
                            if (t53) {
                                void * t54 = (void *)((uint8_t *)&F.l2);
                                uint64_t t55 = gm_l5;
                                if (!((uint64_t)(t55) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr2mvgis129a, 359, 37);
                                uint32_t t56 = (uint32_t)t55;
                                gm_b0_1 t57 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t54, t56);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 358, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t58 = gm_l4;
                uint64_t t59 = (uint64_t)((uint64_t)t58 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t59;
            }
        }
gm_lb1:;
        gm_l8 = ((uint64_t)0ULL);
        void * t60 = gm_l0;
        uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t60) + 688) + 8));
        gm_l7 = t61;
        {
            for (;;) {
                uint64_t t62 = gm_l8;
                uint64_t t63 = gm_l7;
                uint8_t t64 = (t62 < t63);
                if (!t64) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t65 = gm_l8;
                            gm_l9 = t65;
                            {
                                void * t66 = gm_l0;
                                void * t67 = GM_LD(void *, (((uint8_t *)t66) + 688));
                                uint64_t t68 = GM_LD(uint64_t, ((((uint8_t *)t66) + 688) + 8));
                                uint64_t t69 = gm_l9;
                                if ((uintptr_t)t69 >= (uintptr_t)(t68)) gm_trap_index((uintptr_t)t69, t68, gm_srcgr2mvgis129a, 362, 16);
                                memmove(((uint8_t *)&F.l10), (((uint8_t *)t67) + (uintptr_t)t69 * 96), 96);
                            }
                            {
                                void * t70 = gm_l0;
                                void * t71 = (void *)((uint8_t *)&F.l10);
                                gm_t88rcucg1b7uk t72 = gm_l1;
                                gm_f_handler_template_args_dlm07kb_sso7d0d((void *)&gm_l33, (void *)NULL, cx, NULL, t70, t71, t72);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t73 = (uint8_t)((((uint8_t *)&gm_l33))[16] != 0);
                            if (t73) {
                                gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l33));
                                gm_l11 = t74;
                            } else {
                                goto gm_lb8;
                            }
                            void * t75 = (void *)((uint8_t *)&F.l10);
                            gm_b16_8 t76 = gm_l11;
                            gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
                            gm_b16_8 t78 = gm_f_template_map_lfm02i0_sso7d0d((void *)NULL, cx, NULL, t75, t77);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l12 = t78;
                            void * t79 = gm_l0;
                            gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 40));
                            gm_b16_8 t81 = gm_l12;
                            gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
                            gm_t88rcucg1b7uk t83 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t79, t80, t82);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t84 = gm_l1;
                            uint8_t t85 = (!gm_eq9m6mvtmgde(((uint8_t *)&t83), ((uint8_t *)&t84)));
                            if (t85) {
                                goto gm_lb8;
                            }
                            gm_l13 = ((uint8_t)0);
                            gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
                            gm_l14 = t86;
                            gm_l15 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t87 = gm_l15;
                                    uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint8_t t89 = (t87 < t88);
                                    if (!t89) {
                                        goto gm_lb11;
                                    }
                                    {
                                        void * t90 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint64_t t92 = gm_l15;
                                        {
                                            {
                                                uint32_t t93 = GM_LD(uint32_t, (((uint8_t *)t90) + (uintptr_t)t92 * 4));
                                                gm_l16 = t93;
                                                void * t94 = gm_l0;
                                                void * t95 = GM_LD(void *, (((uint8_t *)t94) + 640));
                                                uint64_t t96 = GM_LD(uint64_t, ((((uint8_t *)t94) + 640) + 8));
                                                uint32_t t97 = gm_l16;
                                                if ((uintptr_t)t97 >= (uintptr_t)(t96)) gm_trap_index((uintptr_t)t97, t96, gm_srcgr2mvgis129a, 369, 16);
                                                uint32_t t98 = GM_LD(uint32_t, (((uint8_t *)t95) + (uintptr_t)t97 * 72));
                                                uint32_t t99 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                                                uint8_t t100 = ((t98 == t99));
                                                if (t100) {
                                                    gm_l13 = ((uint8_t)1);
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 368, 9);
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint64_t t101 = gm_l15;
                                    uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
                                    gm_l15 = t102;
                                }
                            }
gm_lb11:;
                            uint8_t t103 = gm_l13;
                            if (t103) {
                                goto gm_lb8;
                            }
                            gm_t9805qtonbsag t104;
                            memset(&t104, 0, sizeof t104);
                            gm_l17 = t104;
                            void * t105 = gm_l0;
                            gm_b16_8 t106 = GM_LD(gm_b16_8, (((uint8_t *)t105) + 728));
                            gm_l18 = t106;
                            gm_l19 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t107 = gm_l19;
                                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                    uint8_t t109 = (t107 < t108);
                                    if (!t109) {
                                        goto gm_lb16;
                                    }
                                    {
                                        void * t110 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                        uint64_t t112 = gm_l19;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l20), (((uint8_t *)t110) + (uintptr_t)t112 * 32), 32);
                                                {
                                                    {
                                                        uint64_t t113 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
                                                        uint64_t t114 = gm_l9;
                                                        uint8_t t115 = ((t113 == t114));
                                                        if (!t115) {
                                                            goto gm_lb22;
                                                        }
                                                        uint64_t t116 = GM_LD(uint64_t, ((((uint8_t *)&gm_l20) + 8) + 8));
                                                        uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                        uint8_t t118 = ((t116 == t117));
                                                        if (!t118) {
                                                            goto gm_lb22;
                                                        }
                                                        gm_l21 = ((uint8_t)1);
                                                        gm_b16_8 t119 = gm_l11;
                                                        gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
                                                        gm_l22 = t120;
                                                        gm_l23 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t121 = gm_l23;
                                                                uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                uint8_t t123 = (t121 < t122);
                                                                if (!t123) {
                                                                    goto gm_lb23;
                                                                }
                                                                {
                                                                    uint64_t t124 = gm_l23;
                                                                    void * t125 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                                    uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                    uint64_t t127 = gm_l23;
                                                                    gm_t88rcucg1b7uk t128 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t125) + (uintptr_t)t127 * 4));
                                                                    gm_tlcm4lvu3g1a8 t129;
                                                                    GM_ST(uint32_t, (uint8_t *)&t129 + 12, 0);
                                                                    GM_ST(uint64_t, ((uint8_t *)&t129 + 0), t124);
                                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t129 + 8), t128);
                                                                    gm_l34 = t129;
                                                                    {
                                                                        {
                                                                            uint64_t t130 = GM_LD(uint64_t, ((uint8_t *)&gm_l34));
                                                                            gm_l24 = t130;
                                                                            gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l34) + 8));
                                                                            gm_l25 = t131;
                                                                            void * t132 = GM_LD(void *, (((uint8_t *)&gm_l20) + 8));
                                                                            uint64_t t133 = GM_LD(uint64_t, ((((uint8_t *)&gm_l20) + 8) + 8));
                                                                            uint64_t t134 = gm_l24;
                                                                            if ((uintptr_t)t134 >= (uintptr_t)(t133)) gm_trap_index((uintptr_t)t134, t133, gm_srcgr2mvgis129a, 377, 24);
                                                                            gm_t88rcucg1b7uk t135 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t132) + (uintptr_t)t134 * 4));
                                                                            gm_t88rcucg1b7uk t136 = gm_l25;
                                                                            uint8_t t137 = (!gm_eq9m6mvtmgde(((uint8_t *)&t135), ((uint8_t *)&t136)));
                                                                            if (t137) {
                                                                                gm_l21 = ((uint8_t)0);
                                                                            }
                                                                            goto gm_lb26;
                                                                        }
gm_lb27:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 376, 17);
                                                                    }
gm_lb26:;
                                                                }
gm_lb25:;
                                                                uint64_t t138 = gm_l23;
                                                                uint64_t t139 = (uint64_t)((uint64_t)t138 + (uint64_t)((uint64_t)1ULL));
                                                                gm_l23 = t139;
                                                            }
                                                        }
gm_lb23:;
                                                        uint8_t t140 = gm_l21;
                                                        if (t140) {
                                                            uint32_t t141 = GM_LD(uint32_t, (((uint8_t *)&gm_l20) + 24));
                                                            gm_t9805qtonbsag t142;
                                                            GM_ST(uint8_t, (uint8_t *)&t142 + 5, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t142 + 6, 0);
                                                            GM_ST(uint32_t, ((uint8_t *)&t142), t141);
                                                            ((uint8_t *)&t142)[4] = 1;
                                                            gm_l17 = t142;
                                                        }
                                                        goto gm_lb21;
                                                    }
gm_lb22:;
                                                }
gm_lb21:;
                                                goto gm_lb19;
                                            }
gm_lb20:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 373, 9);
                                        }
gm_lb19:;
                                    }
gm_lb18:;
                                    uint64_t t143 = gm_l19;
                                    uint64_t t144 = (uint64_t)((uint64_t)t143 + (uint64_t)((uint64_t)1ULL));
                                    gm_l19 = t144;
                                }
                            }
gm_lb16:;
                            {
                                {
                                    uint8_t t145 = (uint8_t)((((uint8_t *)&gm_l17))[4] != 0);
                                    if (!t145) {
                                        goto gm_lb29;
                                    }
                                    uint32_t t146 = GM_LD(uint32_t, ((uint8_t *)&gm_l17));
                                    gm_l26 = t146;
                                    void * t147 = (void *)((uint8_t *)&F.l2);
                                    uint32_t t148 = gm_l26;
                                    gm_b0_1 t149 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t147, t148);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb8;
                                }
gm_lb29:;
                            }
gm_lb28:;
                            {
                                gm_trqfvmjtt4sij t150;
                                gm_f_list_go2qg0b_sso7d0d((void *)&t150, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l27 = t150;
                            }
                            gm_b16_8 t151 = GM_LD(gm_b16_8, (((uint8_t *)&F.l10) + 64));
                            gm_l28 = t151;
                            gm_l29 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t152 = gm_l29;
                                    uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                    uint8_t t154 = (t152 < t153);
                                    if (!t154) {
                                        goto gm_lb30;
                                    }
                                    {
                                        void * t155 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                        uint64_t t156 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                        uint64_t t157 = gm_l29;
                                        {
                                            {
                                                uint32_t t158 = GM_LD(uint32_t, (((uint8_t *)t155) + (uintptr_t)t157 * 4));
                                                gm_l30 = t158;
                                                void * t159 = (void *)((uint8_t *)&F.l27);
                                                void * t160 = gm_l0;
                                                uint32_t t161 = gm_l30;
                                                gm_b16_8 t162 = gm_l11;
                                                gm_b16_8 t163 = GM_LD(gm_b16_8, ((uint8_t *)&t162));
                                                gm_tl874t2atnlh3 t164 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l10) + 84));
                                                uint32_t t165 = gm_f_instantiate_35r5pb2_sso7d0d((void *)NULL, cx, NULL, t160, t161, t163, t164);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b0_1 t166 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t159, t165);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb33;
                                            }
gm_lb34:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 387, 9);
                                        }
gm_lb33:;
                                    }
gm_lb32:;
                                    uint64_t t167 = gm_l29;
                                    uint64_t t168 = (uint64_t)((uint64_t)t167 + (uint64_t)((uint64_t)1ULL));
                                    gm_l29 = t168;
                                }
                            }
gm_lb30:;
                            void * t169 = gm_l0;
                            uint64_t t170 = GM_LD(uint64_t, ((((uint8_t *)t169) + 640) + 8));
                            if (!((uint64_t)(t170) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr2mvgis129a, 388, 15);
                            uint32_t t171 = (uint32_t)t170;
                            gm_l31 = t171;
                            {
                                void * t172 = gm_l0;
                                void * t173 = (void *)(((uint8_t *)t172) + 640);
                                void * t174 = gm_l0;
                                void * t175 = (void *)(((uint8_t *)&F.l10) + 16);
                                gm_b16_8 t176 = gm_l12;
                                gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
                                gm_tiilmfd16v3fc t178;
                                gm_f_subst_eref_kf9o1q5_sso7d0d((void *)&t178, (void *)NULL, cx, NULL, t174, t175, t177);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t88rcucg1b7uk t179 = gm_l1;
                                void * t180 = gm_l0;
                                void * t181 = (void *)(((uint8_t *)&F.l10) + 48);
                                gm_b16_8 t182 = gm_l12;
                                gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&t182));
                                gm_tnpifv20irnph t184 = gm_f_subst_effects_jnlbu5m_sso7d0d((void *)NULL, cx, NULL, t180, t181, t183);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
                                uint8_t t186 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 80));
                                gm_tme3qhp89m2de t187;
                                GM_ST(uint32_t, (uint8_t *)&t187 + 28, 0);
                                GM_ST(uint8_t, (uint8_t *)&t187 + 65, 0);
                                GM_ST(uint16_t, (uint8_t *)&t187 + 66, 0);
                                GM_ST(uint32_t, (uint8_t *)&t187 + 68, 0);
                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t187 + 0), t178);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t187 + 24), t179);
                                GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t187 + 32), t184);
                                GM_ST(gm_b16_8, ((uint8_t *)&t187 + 48), t185);
                                GM_ST(uint8_t, ((uint8_t *)&t187 + 64), t186);
                                gm_b0_1 t188 = gm_f_push_mi6l2kj_sso7d0d((void *)NULL, cx, NULL, t173, &t187);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t189 = gm_l0;
                                void * t190 = (void *)(((uint8_t *)t189) + 728);
                                uint64_t t191 = gm_l9;
                                gm_b16_8 t192 = gm_l11;
                                gm_b16_8 t193 = GM_LD(gm_b16_8, ((uint8_t *)&t192));
                                uint32_t t194 = gm_l31;
                                gm_tm9oc6v1he136 t195;
                                GM_ST(uint32_t, (uint8_t *)&t195 + 28, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t195 + 0), t191);
                                GM_ST(gm_b16_8, ((uint8_t *)&t195 + 8), t193);
                                GM_ST(uint32_t, ((uint8_t *)&t195 + 24), t194);
                                gm_b0_1 t196 = gm_f_push_b9c0fdf_sso7d0d((void *)NULL, cx, NULL, t190, &t195);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t197 = (void *)((uint8_t *)&F.l2);
                            uint32_t t198 = gm_l31;
                            gm_b0_1 t199 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t197, t198);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 361, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t200 = gm_l8;
                uint64_t t201 = (uint64_t)((uint64_t)t200 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t201;
            }
        }
gm_lb6:;
    }
    {
        gm_b16_8 t202 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        F.ret = t202;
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
extern __attribute__((aligned(4))) uint8_t gm_f_ident_is_uo88ron(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_word_byte_q4au58k(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_word_byte_q4au58k F;
    uint8_t gm_l0; /* b */
    uint8_t gm_l1; /* <tmp> */
    uint8_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 35u);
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
    uint8_t t3 = ((t2 == ((uint8_t)95ULL)));
    if (t3) {
        gm_l6 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        gm_l1 = t4;
        uint8_t t5 = gm_l1;
        uint8_t t6 = (((uint8_t)97ULL) <= t5);
        if (t6) {
            uint8_t t7 = gm_l1;
            uint8_t t8 = (t7 <= ((uint8_t)122ULL));
            gm_l7 = t8;
        } else {
            gm_l7 = ((uint8_t)0);
        }
        uint8_t t9 = gm_l7;
        gm_l6 = t9;
    }
    uint8_t t10 = gm_l6;
    if (t10) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint8_t t11 = gm_l0;
        gm_l2 = t11;
        uint8_t t12 = gm_l2;
        uint8_t t13 = (((uint8_t)65ULL) <= t12);
        if (t13) {
            uint8_t t14 = gm_l2;
            uint8_t t15 = (t14 <= ((uint8_t)90ULL));
            gm_l8 = t15;
        } else {
            gm_l8 = ((uint8_t)0);
        }
        uint8_t t16 = gm_l8;
        gm_l5 = t16;
    }
    uint8_t t17 = gm_l5;
    if (t17) {
        gm_l4 = ((uint8_t)1);
    } else {
        uint8_t t18 = gm_l0;
        gm_l3 = t18;
        uint8_t t19 = gm_l3;
        uint8_t t20 = (((uint8_t)48ULL) <= t19);
        if (t20) {
            uint8_t t21 = gm_l3;
            uint8_t t22 = (t21 <= ((uint8_t)57ULL));
            gm_l9 = t22;
        } else {
            gm_l9 = ((uint8_t)0);
        }
        uint8_t t23 = gm_l9;
        gm_l4 = t23;
    }
    uint8_t t24 = gm_l4;
    F.ret = t24;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_may_unify_0noeh56(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_may_unify_0noeh56 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* a */
    gm_t88rcucg1b7uk gm_l2; /* b */
    gm_t88rcucg1b7uk gm_l5; /* x */
    gm_t88rcucg1b7uk gm_l6; /* y */
    gm_t88rcucg1b7uk gm_l7; /* y */
    uint64_t gm_l8; /* m */
    gm_t88rcucg1b7uk gm_l9; /* x */
    gm_tnnjeerolos0a gm_l10; /* i */
    gm_t88rcucg1b7uk gm_l11; /* y */
    uint64_t gm_l12; /* n */
    gm_t88rcucg1b7uk gm_l13; /* y */
    gm_tnnjeerolos0a gm_l14; /* j */
    uint8_t gm_l15; /* c */
    gm_t88rcucg1b7uk gm_l16; /* x */
    uint8_t gm_l17; /* d */
    gm_t88rcucg1b7uk gm_l18; /* y */
    uint8_t gm_l19; /* c */
    gm_t88rcucg1b7uk gm_l20; /* x */
    uint8_t gm_l21; /* d */
    gm_t88rcucg1b7uk gm_l22; /* y */
    uint8_t gm_l23; /* c */
    gm_t88rcucg1b7uk gm_l24; /* x */
    uint8_t gm_l25; /* d */
    gm_t88rcucg1b7uk gm_l26; /* y */
    gm_t88rcucg1b7uk gm_l27; /* x */
    gm_t88rcucg1b7uk gm_l28; /* y */
    gm_t88rcucg1b7uk gm_l29; /* x */
    gm_t88rcucg1b7uk gm_l30; /* y */
    gm_t88rcucg1b7uk gm_l31; /* e1 */
    gm_t88rcucg1b7uk gm_l32; /* o1 */
    gm_t88rcucg1b7uk gm_l33; /* e2 */
    gm_t88rcucg1b7uk gm_l34; /* o2 */
    gm_b16_8 gm_l35; /* x */
    gm_b16_8 gm_l36; /* n */
    gm_b16_8 gm_l37; /* y */
    gm_b16_8 gm_l38; /* m */
    gm_b16_8 gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* i */
    gm_b16_8 gm_l42; /* nm */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* i */
    gm_t88rcucg1b7uk gm_l46; /* p */
    uint32_t gm_l47; /* x */
    gm_b16_8 gm_l48; /* xs */
    uint32_t gm_l49; /* y */
    gm_b16_8 gm_l50; /* ys */
    gm_b16_8 gm_l51; /* <tmp> */
    uint64_t gm_l52; /* <tmp> */
    uint64_t gm_l53; /* i */
    GM_STACK_CHECK(&F, 1606u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    uint8_t gm_l55;
    uint8_t gm_l56;
    uint8_t gm_l57;
    uint8_t gm_l58;
    uint8_t gm_l59;
    uint8_t gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    uint8_t gm_l64;
    gm_tf1bjg81u0glv gm_l65;
    gm_tlcm4lvu3g1a8 gm_l66;
    uint8_t gm_l67;
    gm_tdr8bh2bm3fc8 gm_l68;
    uint8_t gm_l69;
    uint8_t gm_l70;
    {
        gm_t88rcucg1b7uk t69 = gm_l1;
        gm_t88rcucg1b7uk t70 = gm_l2;
        uint8_t t71 = (gm_eq9m6mvtmgde(((uint8_t *)&t69), ((uint8_t *)&t70)));
        if (t71) {
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
        void * t72 = gm_l0;
        void * t73 = (void *)(((uint8_t *)t72) + 8);
        gm_t88rcucg1b7uk t74 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&F.l3, t73, GM_CONV(gm_csguankko4lmhd, t74));
        void * t75 = gm_l0;
        void * t76 = (void *)(((uint8_t *)t75) + 8);
        gm_t88rcucg1b7uk t77 = gm_l2;
        gm_f_kind_jcnt4hm((void *)&F.l4, t76, GM_CONV(gm_csguankko4lmhd, t77));
        {
            {
                uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                uint8_t t79 = (uint8_t)(t78 == ((uint8_t)19ULL));
                if (!t79) {
                    goto gm_lb2;
                }
                gm_l56 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l56 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 201, 8);
        }
gm_lb1:;
        uint8_t t80 = gm_l56;
        if (t80) {
            gm_l55 = ((uint8_t)1);
        } else {
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)19ULL));
                    if (!t82) {
                        goto gm_lb5;
                    }
                    gm_l57 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l57 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 201, 27);
            }
gm_lb4:;
            uint8_t t83 = gm_l57;
            gm_l55 = t83;
        }
        uint8_t t84 = gm_l55;
        if (t84) {
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
        {
            {
                {
                    uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)20ULL));
                    if (!t86) {
                        goto gm_lb8;
                    }
                    gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l3) + 8) + 4));
                    gm_l5 = t87;
                    {
                        {
                            {
                                {
                                    uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                    uint8_t t89 = (uint8_t)(t88 == ((uint8_t)20ULL));
                                    if (!t89) {
                                        goto gm_lb12;
                                    }
                                    gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 4));
                                    gm_l6 = t90;
                                    goto gm_lb11;
                                }
gm_lb12:;
                                {
                                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)11ULL));
                                    if (!t92) {
                                        goto gm_lb13;
                                    }
                                    gm_t88rcucg1b7uk t93 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 8));
                                    gm_l6 = t93;
                                    goto gm_lb11;
                                }
gm_lb13:;
                                goto gm_lb10;
                            }
gm_lb11:;
                            void * t94 = gm_l0;
                            gm_t88rcucg1b7uk t95 = gm_l5;
                            gm_t88rcucg1b7uk t96 = gm_l6;
                            uint8_t t97 = gm_f_may_unify_0noeh56(t94, GM_CONV(gm_csguankko4lmhd, t95), GM_CONV(gm_csguankko4lmhd, t96));
                            F.ret = t97;
                            goto gm_fret;
                        }
gm_lb10:;
                        {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
gm_lb14:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 203, 30);
                    }
gm_lb9:;
                }
gm_lb8:;
                {
                    uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t99 = (uint8_t)(t98 == ((uint8_t)11ULL));
                    if (!t99) {
                        goto gm_lb15;
                    }
                    uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                    gm_l8 = t100;
                    gm_t88rcucg1b7uk t101 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l3) + 8) + 8));
                    gm_l9 = t101;
                    gm_tnnjeerolos0a t102 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&F.l3) + 8) + 12));
                    gm_l10 = t102;
                    {
                        {
                            uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t104 = (uint8_t)(t103 == ((uint8_t)20ULL));
                            if (!t104) {
                                goto gm_lb17;
                            }
                            gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 4));
                            gm_l11 = t105;
                            void * t106 = gm_l0;
                            gm_t88rcucg1b7uk t107 = gm_l9;
                            gm_t88rcucg1b7uk t108 = gm_l11;
                            uint8_t t109 = gm_f_may_unify_0noeh56(t106, GM_CONV(gm_csguankko4lmhd, t107), GM_CONV(gm_csguankko4lmhd, t108));
                            F.ret = t109;
                            goto gm_fret;
                        }
gm_lb17:;
                        {
                            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t111 = (uint8_t)(t110 == ((uint8_t)11ULL));
                            if (!t111) {
                                goto gm_lb18;
                            }
                            uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                            gm_l12 = t112;
                            gm_t88rcucg1b7uk t113 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 8));
                            gm_l13 = t113;
                            gm_tnnjeerolos0a t114 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&F.l4) + 8) + 12));
                            gm_l14 = t114;
                            uint64_t t115 = gm_l8;
                            uint64_t t116 = gm_l12;
                            uint8_t t117 = ((t115 == t116));
                            if (t117) {
                                gm_tnnjeerolos0a t118 = gm_l10;
                                gm_tnnjeerolos0a t119 = gm_l14;
                                uint8_t t120 = gm_f_array_kind_same_rl3epej(t118, t119);
                                gm_l59 = t120;
                            } else {
                                gm_l59 = ((uint8_t)0);
                            }
                            uint8_t t121 = gm_l59;
                            if (t121) {
                                void * t122 = gm_l0;
                                gm_t88rcucg1b7uk t123 = gm_l9;
                                gm_t88rcucg1b7uk t124 = gm_l13;
                                uint8_t t125 = gm_f_may_unify_0noeh56(t122, GM_CONV(gm_csguankko4lmhd, t123), GM_CONV(gm_csguankko4lmhd, t124));
                                gm_l58 = t125;
                            } else {
                                gm_l58 = ((uint8_t)0);
                            }
                            uint8_t t126 = gm_l58;
                            F.ret = t126;
                            goto gm_fret;
                        }
gm_lb18:;
                        {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 207, 28);
                    }
gm_lb16:;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t127 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t128 = (uint8_t)(t127 == ((uint8_t)8ULL));
                    if (!t128) {
                        goto gm_lb20;
                    }
                    uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 8));
                    gm_l15 = t129;
                    gm_t88rcucg1b7uk t130 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l3) + 8) + 4));
                    gm_l16 = t130;
                    {
                        {
                            uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t132 = (uint8_t)(t131 == ((uint8_t)8ULL));
                            if (!t132) {
                                goto gm_lb22;
                            }
                            uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 8));
                            gm_l17 = t133;
                            gm_t88rcucg1b7uk t134 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 4));
                            gm_l18 = t134;
                            uint8_t t135 = gm_l15;
                            uint8_t t136 = gm_l17;
                            uint8_t t137 = ((t135 == t136));
                            if (t137) {
                                void * t138 = gm_l0;
                                gm_t88rcucg1b7uk t139 = gm_l16;
                                gm_t88rcucg1b7uk t140 = gm_l18;
                                uint8_t t141 = gm_f_may_unify_0noeh56(t138, GM_CONV(gm_csguankko4lmhd, t139), GM_CONV(gm_csguankko4lmhd, t140));
                                gm_l60 = t141;
                            } else {
                                gm_l60 = ((uint8_t)0);
                            }
                            uint8_t t142 = gm_l60;
                            F.ret = t142;
                            goto gm_fret;
                        }
gm_lb22:;
                    }
gm_lb21:;
                    goto gm_lb7;
                }
gm_lb20:;
                {
                    uint8_t t143 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t144 = (uint8_t)(t143 == ((uint8_t)10ULL));
                    if (!t144) {
                        goto gm_lb23;
                    }
                    uint8_t t145 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 8));
                    gm_l19 = t145;
                    gm_t88rcucg1b7uk t146 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l3) + 8) + 4));
                    gm_l20 = t146;
                    {
                        {
                            uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t148 = (uint8_t)(t147 == ((uint8_t)10ULL));
                            if (!t148) {
                                goto gm_lb25;
                            }
                            uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 8));
                            gm_l21 = t149;
                            gm_t88rcucg1b7uk t150 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 4));
                            gm_l22 = t150;
                            uint8_t t151 = gm_l19;
                            uint8_t t152 = gm_l21;
                            uint8_t t153 = ((t151 == t152));
                            if (t153) {
                                void * t154 = gm_l0;
                                gm_t88rcucg1b7uk t155 = gm_l20;
                                gm_t88rcucg1b7uk t156 = gm_l22;
                                uint8_t t157 = gm_f_may_unify_0noeh56(t154, GM_CONV(gm_csguankko4lmhd, t155), GM_CONV(gm_csguankko4lmhd, t156));
                                gm_l61 = t157;
                            } else {
                                gm_l61 = ((uint8_t)0);
                            }
                            uint8_t t158 = gm_l61;
                            F.ret = t158;
                            goto gm_fret;
                        }
gm_lb25:;
                    }
gm_lb24:;
                    goto gm_lb7;
                }
gm_lb23:;
                {
                    uint8_t t159 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t160 = (uint8_t)(t159 == ((uint8_t)9ULL));
                    if (!t160) {
                        goto gm_lb26;
                    }
                    uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 8));
                    gm_l23 = t161;
                    gm_t88rcucg1b7uk t162 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l3) + 8) + 4));
                    gm_l24 = t162;
                    {
                        {
                            uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t164 = (uint8_t)(t163 == ((uint8_t)9ULL));
                            if (!t164) {
                                goto gm_lb28;
                            }
                            uint8_t t165 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 8));
                            gm_l25 = t165;
                            gm_t88rcucg1b7uk t166 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 4));
                            gm_l26 = t166;
                            uint8_t t167 = gm_l23;
                            uint8_t t168 = gm_l25;
                            uint8_t t169 = ((t167 == t168));
                            if (t169) {
                                void * t170 = gm_l0;
                                gm_t88rcucg1b7uk t171 = gm_l24;
                                gm_t88rcucg1b7uk t172 = gm_l26;
                                uint8_t t173 = gm_f_may_unify_0noeh56(t170, GM_CONV(gm_csguankko4lmhd, t171), GM_CONV(gm_csguankko4lmhd, t172));
                                gm_l62 = t173;
                            } else {
                                gm_l62 = ((uint8_t)0);
                            }
                            uint8_t t174 = gm_l62;
                            F.ret = t174;
                            goto gm_fret;
                        }
gm_lb28:;
                    }
gm_lb27:;
                    goto gm_lb7;
                }
gm_lb26:;
            }
            {
                {
                    uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t176 = (uint8_t)(t175 == ((uint8_t)13ULL));
                    if (!t176) {
                        goto gm_lb29;
                    }
                    gm_t88rcucg1b7uk t177 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l3) + 8));
                    gm_l27 = t177;
                    {
                        {
                            uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t179 = (uint8_t)(t178 == ((uint8_t)13ULL));
                            if (!t179) {
                                goto gm_lb31;
                            }
                            gm_t88rcucg1b7uk t180 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 8));
                            gm_l28 = t180;
                            void * t181 = gm_l0;
                            gm_t88rcucg1b7uk t182 = gm_l27;
                            gm_t88rcucg1b7uk t183 = gm_l28;
                            uint8_t t184 = gm_f_may_unify_0noeh56(t181, GM_CONV(gm_csguankko4lmhd, t182), GM_CONV(gm_csguankko4lmhd, t183));
                            F.ret = t184;
                            goto gm_fret;
                        }
gm_lb31:;
                    }
gm_lb30:;
                    goto gm_lb7;
                }
gm_lb29:;
                {
                    uint8_t t185 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t186 = (uint8_t)(t185 == ((uint8_t)18ULL));
                    if (!t186) {
                        goto gm_lb32;
                    }
                    gm_t88rcucg1b7uk t187 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l3) + 8));
                    gm_l29 = t187;
                    {
                        {
                            uint8_t t188 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t189 = (uint8_t)(t188 == ((uint8_t)18ULL));
                            if (!t189) {
                                goto gm_lb34;
                            }
                            gm_t88rcucg1b7uk t190 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 8));
                            gm_l30 = t190;
                            void * t191 = gm_l0;
                            gm_t88rcucg1b7uk t192 = gm_l29;
                            gm_t88rcucg1b7uk t193 = gm_l30;
                            uint8_t t194 = gm_f_may_unify_0noeh56(t191, GM_CONV(gm_csguankko4lmhd, t192), GM_CONV(gm_csguankko4lmhd, t193));
                            F.ret = t194;
                            goto gm_fret;
                        }
gm_lb34:;
                    }
gm_lb33:;
                    goto gm_lb7;
                }
gm_lb32:;
                {
                    uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t196 = (uint8_t)(t195 == ((uint8_t)14ULL));
                    if (!t196) {
                        goto gm_lb35;
                    }
                    gm_t88rcucg1b7uk t197 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l3) + 8));
                    gm_l31 = t197;
                    gm_t88rcucg1b7uk t198 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l3) + 8) + 4));
                    gm_l32 = t198;
                    {
                        {
                            uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t200 = (uint8_t)(t199 == ((uint8_t)14ULL));
                            if (!t200) {
                                goto gm_lb37;
                            }
                            gm_t88rcucg1b7uk t201 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 8));
                            gm_l33 = t201;
                            gm_t88rcucg1b7uk t202 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l4) + 8) + 4));
                            gm_l34 = t202;
                            void * t203 = gm_l0;
                            gm_t88rcucg1b7uk t204 = gm_l31;
                            gm_t88rcucg1b7uk t205 = gm_l33;
                            uint8_t t206 = gm_f_may_unify_0noeh56(t203, GM_CONV(gm_csguankko4lmhd, t204), GM_CONV(gm_csguankko4lmhd, t205));
                            if (t206) {
                                void * t207 = gm_l0;
                                gm_t88rcucg1b7uk t208 = gm_l32;
                                gm_t88rcucg1b7uk t209 = gm_l34;
                                uint8_t t210 = gm_f_may_unify_0noeh56(t207, GM_CONV(gm_csguankko4lmhd, t208), GM_CONV(gm_csguankko4lmhd, t209));
                                gm_l63 = t210;
                            } else {
                                gm_l63 = ((uint8_t)0);
                            }
                            uint8_t t211 = gm_l63;
                            F.ret = t211;
                            goto gm_fret;
                        }
gm_lb37:;
                    }
gm_lb36:;
                    goto gm_lb7;
                }
gm_lb35:;
                {
                    uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t213 = (uint8_t)(t212 == ((uint8_t)12ULL));
                    if (!t213) {
                        goto gm_lb38;
                    }
                    gm_b16_8 t214 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 8));
                    gm_l35 = t214;
                    gm_b16_8 t215 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l3) + 8) + 16));
                    gm_l36 = t215;
                    {
                        {
                            uint8_t t216 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t217 = (uint8_t)(t216 == ((uint8_t)12ULL));
                            if (!t217) {
                                goto gm_lb40;
                            }
                            gm_b16_8 t218 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 8));
                            gm_l37 = t218;
                            gm_b16_8 t219 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 8) + 16));
                            gm_l38 = t219;
                            uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                            uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                            uint8_t t222 = (!(t220 == t221));
                            if (t222) {
                                gm_l64 = ((uint8_t)1);
                            } else {
                                uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                uint8_t t225 = (!(t223 == t224));
                                gm_l64 = t225;
                            }
                            uint8_t t226 = gm_l64;
                            if (t226) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            gm_b16_8 t227 = gm_l36;
                            gm_l39 = t227;
                            gm_l40 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t228 = gm_l40;
                                    uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                    uint8_t t230 = (t228 < t229);
                                    if (!t230) {
                                        goto gm_lb41;
                                    }
                                    {
                                        uint64_t t231 = gm_l40;
                                        void * t232 = GM_LD(void *, ((uint8_t *)&gm_l39));
                                        uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                        uint64_t t234 = gm_l40;
                                        gm_b16_8 t235 = GM_LD(gm_b16_8, (((uint8_t *)t232) + (uintptr_t)t234 * 16));
                                        GM_ST(uint64_t, ((uint8_t *)&gm_l65 + 0), t231);
                                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l65 + 8), t235);
                                        {
                                            {
                                                uint64_t t236 = GM_LD(uint64_t, ((uint8_t *)&gm_l65));
                                                gm_l41 = t236;
                                                gm_b16_8 t237 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l65) + 8));
                                                gm_l42 = t237;
                                                gm_b16_8 t238 = gm_l42;
                                                void * t239 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                                uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                                uint64_t t241 = gm_l41;
                                                if ((uintptr_t)t241 >= (uintptr_t)(t240)) gm_trap_index((uintptr_t)t241, t240, gm_srcgr2mvgis129a, 221, 30);
                                                gm_b16_8 t242 = GM_LD(gm_b16_8, (((uint8_t *)t239) + (uintptr_t)t241 * 16));
                                                uint8_t t243 = (!gm_eq0iqiubfm7e(((uint8_t *)&t238), ((uint8_t *)&t242)));
                                                if (t243) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                goto gm_lb44;
                                            }
gm_lb45:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 220, 13);
                                        }
gm_lb44:;
                                    }
gm_lb43:;
                                    uint64_t t244 = gm_l40;
                                    uint64_t t245 = (uint64_t)((uint64_t)t244 + (uint64_t)((uint64_t)1ULL));
                                    gm_l40 = t245;
                                }
                            }
gm_lb41:;
                            gm_b16_8 t246 = gm_l35;
                            gm_l43 = t246;
                            gm_l44 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t247 = gm_l44;
                                    uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                    uint8_t t249 = (t247 < t248);
                                    if (!t249) {
                                        goto gm_lb46;
                                    }
                                    {
                                        uint64_t t250 = gm_l44;
                                        void * t251 = GM_LD(void *, ((uint8_t *)&gm_l43));
                                        uint64_t t252 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                        uint64_t t253 = gm_l44;
                                        gm_t88rcucg1b7uk t254 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t251) + (uintptr_t)t253 * 4));
                                        gm_tlcm4lvu3g1a8 t255;
                                        GM_ST(uint32_t, (uint8_t *)&t255 + 12, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t255 + 0), t250);
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t255 + 8), t254);
                                        gm_l66 = t255;
                                        {
                                            {
                                                uint64_t t256 = GM_LD(uint64_t, ((uint8_t *)&gm_l66));
                                                gm_l45 = t256;
                                                gm_t88rcucg1b7uk t257 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l66) + 8));
                                                gm_l46 = t257;
                                                void * t258 = gm_l0;
                                                gm_t88rcucg1b7uk t259 = gm_l46;
                                                void * t260 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                uint64_t t261 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                uint64_t t262 = gm_l45;
                                                if ((uintptr_t)t262 >= (uintptr_t)(t261)) gm_trap_index((uintptr_t)t262, t261, gm_srcgr2mvgis129a, 224, 40);
                                                gm_t88rcucg1b7uk t263 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t260) + (uintptr_t)t262 * 4));
                                                uint8_t t264 = gm_f_may_unify_0noeh56(t258, GM_CONV(gm_csguankko4lmhd, t259), GM_CONV(gm_csguankko4lmhd, t263));
                                                uint8_t t265 = (uint8_t)!t264;
                                                if (t265) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                goto gm_lb49;
                                            }
gm_lb50:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 223, 13);
                                        }
gm_lb49:;
                                    }
gm_lb48:;
                                    uint64_t t266 = gm_l44;
                                    uint64_t t267 = (uint64_t)((uint64_t)t266 + (uint64_t)((uint64_t)1ULL));
                                    gm_l44 = t267;
                                }
                            }
gm_lb46:;
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
gm_lb40:;
                    }
gm_lb39:;
                    goto gm_lb7;
                }
gm_lb38:;
            }
            {
                {
                    uint8_t t268 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t269 = (uint8_t)(t268 == ((uint8_t)17ULL));
                    if (!t269) {
                        goto gm_lb51;
                    }
                    uint32_t t270 = GM_LD(uint32_t, (((uint8_t *)&F.l3) + 8));
                    gm_l47 = t270;
                    gm_b16_8 t271 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l3) + 8) + 8));
                    gm_l48 = t271;
                    {
                        {
                            uint8_t t272 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t273 = (uint8_t)(t272 == ((uint8_t)17ULL));
                            if (!t273) {
                                goto gm_lb53;
                            }
                            uint32_t t274 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
                            gm_l49 = t274;
                            gm_b16_8 t275 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 8) + 8));
                            gm_l50 = t275;
                            void * t276 = gm_l0;
                            void * t277 = (void *)(((uint8_t *)t276) + 8);
                            uint32_t t278 = gm_l47;
                            uint32_t t279 = gm_f_template_9o92cvv(t277, t278);
                            void * t280 = gm_l0;
                            void * t281 = (void *)(((uint8_t *)t280) + 8);
                            uint32_t t282 = gm_l49;
                            uint32_t t283 = gm_f_template_9o92cvv(t281, t282);
                            uint8_t t284 = (!(t279 == t283));
                            if (t284) {
                                gm_l67 = ((uint8_t)1);
                            } else {
                                uint64_t t285 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                uint8_t t287 = (!(t285 == t286));
                                gm_l67 = t287;
                            }
                            uint8_t t288 = gm_l67;
                            if (t288) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            gm_b16_8 t289 = gm_l48;
                            gm_l51 = t289;
                            gm_l52 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t290 = gm_l52;
                                    uint64_t t291 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                    uint8_t t292 = (t290 < t291);
                                    if (!t292) {
                                        goto gm_lb54;
                                    }
                                    {
                                        {
                                            uint64_t t293 = gm_l52;
                                            void * t294 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                            uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                            uint64_t t296 = gm_l52;
                                            gm_toa2vhe3l4hfr t297 = GM_LD(gm_toa2vhe3l4hfr, (((uint8_t *)t294) + (uintptr_t)t296 * 40));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l68 + 0), t293);
                                            GM_ST(gm_toa2vhe3l4hfr, ((uint8_t *)&gm_l68 + 8), t297);
                                        }
                                        {
                                            {
                                                uint64_t t298 = GM_LD(uint64_t, ((uint8_t *)&gm_l68));
                                                gm_l53 = t298;
                                                {
                                                    memmove(((uint8_t *)&F.l54), (((uint8_t *)&gm_l68) + 8), 40);
                                                }
                                                {
                                                    void * t299 = gm_l0;
                                                    void * t300 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                                    uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                    uint64_t t302 = gm_l53;
                                                    if ((uintptr_t)t302 >= (uintptr_t)(t301)) gm_trap_index((uintptr_t)t302, t301, gm_srcgr2mvgis129a, 231, 44);
                                                    uint8_t t303 = gm_f_arg_may_unify_qmi580g(t299, &(*(gm_toa2vhe3l4hfr *)((uint8_t *)&F.l54)), &(*(gm_toa2vhe3l4hfr *)(((uint8_t *)t300) + (uintptr_t)t302 * 40)));
                                                    uint8_t t304 = (uint8_t)!t303;
                                                    if (t304) {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                }
                                                goto gm_lb57;
                                            }
gm_lb58:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 230, 13);
                                        }
gm_lb57:;
                                    }
gm_lb56:;
                                    uint64_t t305 = gm_l52;
                                    uint64_t t306 = (uint64_t)((uint64_t)t305 + (uint64_t)((uint64_t)1ULL));
                                    gm_l52 = t306;
                                }
                            }
gm_lb54:;
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
gm_lb53:;
                    }
gm_lb52:;
                    goto gm_lb7;
                }
gm_lb51:;
            }
            {
                {
                    uint8_t t307 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t308 = (uint8_t)(t307 == ((uint8_t)15ULL));
                    if (!t308) {
                        goto gm_lb59;
                    }
                    {
                        {
                            uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t310 = (uint8_t)(t309 == ((uint8_t)15ULL));
                            if (!t310) {
                                goto gm_lb61;
                            }
                            gm_l69 = ((uint8_t)1);
                            goto gm_lb60;
                        }
gm_lb61:;
                        {
                            gm_l69 = ((uint8_t)0);
                            goto gm_lb60;
                        }
gm_lb62:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 236, 26);
                    }
gm_lb60:;
                    uint8_t t311 = gm_l69;
                    F.ret = t311;
                    goto gm_fret;
                }
gm_lb59:;
                {
                    uint8_t t312 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t313 = (uint8_t)(t312 == ((uint8_t)16ULL));
                    if (!t313) {
                        goto gm_lb63;
                    }
                    {
                        {
                            uint8_t t314 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t315 = (uint8_t)(t314 == ((uint8_t)16ULL));
                            if (!t315) {
                                goto gm_lb65;
                            }
                            gm_l70 = ((uint8_t)1);
                            goto gm_lb64;
                        }
gm_lb65:;
                        {
                            gm_l70 = ((uint8_t)0);
                            goto gm_lb64;
                        }
gm_lb66:;
                        gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 237, 29);
                    }
gm_lb64:;
                    uint8_t t316 = gm_l70;
                    F.ret = t316;
                    goto gm_fret;
                }
gm_lb63:;
                {
                    goto gm_lb7;
                }
gm_lb67:;
                gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 202, 5);
            }
        }
gm_lb7:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_missing_decl_clause_9p74ovr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, void * a4) {
    struct gm_fr_missing_decl_clause_9p74ovr F;
    void * gm_l0; /* s */
    void * gm_l1; /* h */
    void * gm_l2; /* eref */
    void * gm_l3; /* o */
    void * gm_l4; /* effects */
    uint8_t gm_l6; /* needs_itself */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tiilmfd16v3fc gm_l9; /* e */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_b16_8 gm_l14; /* args */
    gm_b16_8 gm_l15; /* params */
    gm_b16_8 gm_l16; /* eff */
    gm_b16_8 gm_l17; /* clause */
    gm_tl874t2atnlh3 gm_l18; /* end */
    gm_b16_8 gm_l20; /* text */
    uint64_t gm_l21; /* last */
    uint32_t gm_l22; /* at */
    GM_STACK_CHECK(&F, 1808u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    {
        void * t19 = gm_l1;
        gm_tl874t2atnlh3 t20 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t19) + 80));
        void * t21 = gm_l3;
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)t21));
        gm_tnpifv20irnph t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t22);
        gm_b16_8 t24 = gm_f_format_tv3i6qj((void *)NULL, cx, NULL, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        gm_t4gut2c9fj1kt t26;
        gm_f_error_s6hn871((void *)&t26, (void *)NULL, cx, NULL, t20, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t26;
    }
    gm_l6 = ((uint8_t)0);
    void * t27 = gm_l4;
    gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)t27));
    gm_l7 = t28;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t29 = gm_l8;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb1;
            }
            {
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t34 = gm_l8;
                {
                    {
                        memmove(((uint8_t *)&gm_l9), (((uint8_t *)t32) + (uintptr_t)t34 * 24), 24);
                        uint32_t t35 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                        void * t36 = gm_l2;
                        uint32_t t37 = GM_LD(uint32_t, ((uint8_t *)t36));
                        uint8_t t38 = ((t35 == t37));
                        if (t38) {
                            gm_l6 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 403, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l8;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t40;
        }
    }
gm_lb1:;
    {
        {
            uint8_t t41 = gm_l6;
            if (!t41) {
                goto gm_lb7;
            }
            void * t42 = gm_l3;
            gm_t9qkh0rsooc8d t43 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t42) + 16));
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&t43) + 0));
            uint8_t t45 = (uint8_t)(!(t44 == ((uint8_t)2ULL)));
            if (!t45) {
                goto gm_lb7;
            }
            void * t46 = gm_l1;
            uint32_t t47 = GM_LD(uint32_t, ((((uint8_t *)t46) + 80) + 8));
            void * t48 = gm_l1;
            uint32_t t49 = GM_LD(uint32_t, ((((uint8_t *)t48) + 80) + 4));
            uint8_t t50 = (t47 > t49);
            if (!t50) {
                goto gm_lb7;
            }
            {
                gm_trqfvmjtt4sij t51;
                gm_f_list_epvducg((void *)&t51, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l10 = t51;
            }
            void * t52 = gm_l3;
            gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)t52) + 24));
            gm_l11 = t53;
            gm_l12 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t54 = gm_l12;
                    uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t56 = (t54 < t55);
                    if (!t56) {
                        goto gm_lb8;
                    }
                    {
                        void * t57 = GM_LD(void *, ((uint8_t *)&gm_l11));
                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t t59 = gm_l12;
                        {
                            {
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)t57) + (uintptr_t)t59 * 56), 56);
                                void * t60 = (void *)((uint8_t *)&F.l10);
                                gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                gm_b0_1 t62 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 408, 9);
                        }
gm_lb11:;
                    }
gm_lb10:;
                    uint64_t t63 = gm_l12;
                    uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t64;
                }
            }
gm_lb8:;
            gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
            gm_b16_8 t67;
            GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sg5gdnrith2i6));
            GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(2));
            gm_b16_8 t68 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t66, t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l14 = t68;
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            uint8_t t70 = (t69 > ((uint64_t)0ULL));
            if (t70) {
                gm_b16_8 t71 = gm_l14;
                gm_tnpifv20irnph t72;
                GM_ST(gm_b16_8, ((uint8_t *)&t72 + 0), t71);
                gm_b16_8 t73 = gm_f_format_vjlriis((void *)NULL, cx, NULL, t72);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&t73));
                gm_l15 = t74;
            } else {
                gm_b16_8 t75;
                GM_ST(void *, (uint8_t *)&t75, (void *)(gm_sho5nuaja1vvf));
                GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(4));
                gm_l15 = t75;
            }
            void * t76 = gm_l0;
            void * t77 = GM_LD(void *, (((uint8_t *)t76) + 1144));
            uint64_t t78 = GM_LD(uint64_t, ((((uint8_t *)t76) + 1144) + 8));
            void * t79 = gm_l2;
            uint32_t t80 = GM_LD(uint32_t, ((uint8_t *)t79));
            if ((uintptr_t)t80 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t80, t78, gm_srcgr2mvgis129a, 411, 16);
            gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)t77) + (uintptr_t)t80 * 56));
            gm_l16 = t81;
            {
                void * t82 = gm_l3;
                gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)t82));
                gm_b16_8 t84 = gm_l15;
                gm_b16_8 t85 = gm_l16;
                void * t86 = gm_l3;
                gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)t86));
                gm_b16_8 t88 = gm_l14;
                gm_tud7oovfvnf43 t89;
                GM_ST(gm_b16_8, ((uint8_t *)&t89 + 0), t83);
                GM_ST(gm_b16_8, ((uint8_t *)&t89 + 16), t84);
                GM_ST(gm_b16_8, ((uint8_t *)&t89 + 32), t85);
                GM_ST(gm_b16_8, ((uint8_t *)&t89 + 48), t87);
                GM_ST(gm_b16_8, ((uint8_t *)&t89 + 64), t88);
                gm_b16_8 t90 = gm_f_format_lcdfep5((void *)NULL, cx, NULL, &t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l17 = t90;
            }
            void * t91 = (void *)((uint8_t *)&F.l5);
            gm_b16_8 t92;
            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_s7356otkneuq6));
            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(100));
            gm_b0_1 t93 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t91, t92);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t94 = gm_l1;
            uint32_t t95 = GM_LD(uint32_t, (((uint8_t *)t94) + 80));
            void * t96 = gm_l1;
            uint32_t t97 = GM_LD(uint32_t, ((((uint8_t *)t96) + 80) + 8));
            uint32_t x100 = t97;
            uint32_t r98 = (uint32_t)(x100 - ((uint32_t)1ULL)); bool o99 = r98 > x100;
            if (o99) gm_trap("integer overflow in `-`", gm_srcgr2mvgis129a, 415, 51);
            uint32_t t101 = r98;
            void * t102 = gm_l1;
            uint32_t t103 = GM_LD(uint32_t, ((((uint8_t *)t102) + 80) + 8));
            uint32_t x106 = t103;
            uint32_t r104 = (uint32_t)(x106 - ((uint32_t)1ULL)); bool o105 = r104 > x106;
            if (o105) gm_trap("integer overflow in `-`", gm_srcgr2mvgis129a, 415, 70);
            uint32_t t107 = r104;
            gm_tl874t2atnlh3 t108;
            GM_ST(uint32_t, ((uint8_t *)&t108 + 0), t95);
            GM_ST(uint32_t, ((uint8_t *)&t108 + 4), t101);
            GM_ST(uint32_t, ((uint8_t *)&t108 + 8), t107);
            gm_l18 = t108;
            {
                gm_trqfvmjtt4sij t109;
                gm_f_list_jekodor((void *)&t109, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l19 = t109;
            }
            void * t110 = gm_l0;
            void * t111 = GM_LD(void *, ((uint8_t *)t110));
            void * t112 = GM_LD(void *, ((uint8_t *)t111));
            void * t113 = GM_LD(void *, ((uint8_t *)t112));
            uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)t112) + 8));
            void * t115 = gm_l1;
            uint32_t t116 = GM_LD(uint32_t, (((uint8_t *)t115) + 80));
            if ((uintptr_t)t116 >= (uintptr_t)(t114)) gm_trap_index((uintptr_t)t116, t114, gm_srcgr2mvgis129a, 417, 17);
            gm_b16_8 t117 = GM_LD(gm_b16_8, ((((uint8_t *)t113) + (uintptr_t)t116 * 80) + 16));
            gm_l20 = t117;
            uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)&gm_l18) + 4));
            uint64_t t119 = (uint64_t)t118;
            gm_l21 = t119;
            {
                for (;;) {
                    uint64_t t120 = gm_l21;
                    uint8_t t121 = (t120 > ((uint64_t)0ULL));
                    if (!t121) {
                        goto gm_lb13;
                    }
                    void * t122 = GM_LD(void *, ((uint8_t *)&gm_l20));
                    uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                    uint64_t t124 = gm_l21;
                    uint64_t x127 = t124;
                    uint64_t r125 = (uint64_t)(x127 - ((uint64_t)1ULL)); bool o126 = r125 > x127;
                    if (o126) gm_trap("integer overflow in `-`", gm_srcgr2mvgis129a, 419, 33);
                    uint64_t t128 = r125;
                    if ((uintptr_t)t128 >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)t128, t123, gm_srcgr2mvgis129a, 419, 28);
                    uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)t122) + (uintptr_t)t128 * 1));
                    gm_t2abnvcnt53ot t130;
                    GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)32ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t130 + 1), ((uint8_t)9ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t130 + 2), ((uint8_t)10ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t130 + 3), ((uint8_t)13ULL));
                    uint8_t t131 = 0;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t130) + 0, ((uint8_t *)&t129))) t131 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t130) + 1, ((uint8_t *)&t129))) t131 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t130) + 2, ((uint8_t *)&t129))) t131 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t130) + 3, ((uint8_t *)&t129))) t131 = 1;
                    uint8_t t132 = (uint8_t)(t131);
                    if (!t132) {
                        goto gm_lb13;
                    }
                    {
                        uint64_t t133 = gm_l21;
                        uint64_t x136 = t133;
                        uint64_t r134 = (uint64_t)(x136 - ((uint64_t)1ULL)); bool o135 = r134 > x136;
                        if (o135) gm_trap("integer overflow in `-`", gm_srcgr2mvgis129a, 419, 72);
                        uint64_t t137 = r134;
                        gm_l21 = t137;
                    }
gm_lb15:;
                }
            }
gm_lb13:;
            {
                {
                    uint64_t t138 = gm_l21;
                    uint8_t t139 = (t138 > ((uint64_t)0ULL));
                    if (!t139) {
                        goto gm_lb17;
                    }
                    void * t140 = GM_LD(void *, ((uint8_t *)&gm_l20));
                    uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                    uint64_t t142 = gm_l21;
                    uint64_t x145 = t142;
                    uint64_t r143 = (uint64_t)(x145 - ((uint64_t)1ULL)); bool o144 = r143 > x145;
                    if (o144) gm_trap("integer overflow in `-`", gm_srcgr2mvgis129a, 420, 30);
                    uint64_t t146 = r143;
                    if ((uintptr_t)t146 >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)t146, t141, gm_srcgr2mvgis129a, 420, 25);
                    uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)t140) + (uintptr_t)t146 * 1));
                    gm_tqs5p4n2tq19v t148;
                    GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)44ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t148 + 1), ((uint8_t)123ULL));
                    uint8_t t149 = 0;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t148) + 0, ((uint8_t *)&t147))) t149 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t148) + 1, ((uint8_t *)&t147))) t149 = 1;
                    uint8_t t150 = (uint8_t)(!t149);
                    if (!t150) {
                        goto gm_lb17;
                    }
                    uint64_t t151 = gm_l21;
                    if (!((uint64_t)(t151) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr2mvgis129a, 421, 19);
                    uint32_t t152 = (uint32_t)t151;
                    gm_l22 = t152;
                    void * t153 = (void *)((uint8_t *)&F.l19);
                    void * t154 = gm_l1;
                    uint32_t t155 = GM_LD(uint32_t, (((uint8_t *)t154) + 80));
                    uint32_t t156 = gm_l22;
                    uint32_t t157 = gm_l22;
                    gm_tl874t2atnlh3 t158;
                    GM_ST(uint32_t, ((uint8_t *)&t158 + 0), t155);
                    GM_ST(uint32_t, ((uint8_t *)&t158 + 4), t156);
                    GM_ST(uint32_t, ((uint8_t *)&t158 + 8), t157);
                    gm_b16_8 t159;
                    GM_ST(void *, (uint8_t *)&t159, (void *)(gm_sc8o4oaph9gbr));
                    GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(1));
                    gm_tbgd14esf0jvi t160;
                    GM_ST(uint32_t, (uint8_t *)&t160 + 12, 0);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t160 + 0), t158);
                    GM_ST(gm_b16_8, ((uint8_t *)&t160 + 16), t159);
                    gm_b0_1 t161 = gm_f_push_k96mobn((void *)NULL, cx, NULL, t153, &t160);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb16;
                }
gm_lb17:;
            }
gm_lb16:;
            {
                void * t162 = (void *)((uint8_t *)&F.l19);
                gm_tl874t2atnlh3 t163 = gm_l18;
                gm_b16_8 t164 = gm_l17;
                gm_tnpifv20irnph t165;
                GM_ST(gm_b16_8, ((uint8_t *)&t165 + 0), t164);
                gm_b16_8 t166 = gm_f_format_2jvuiro((void *)NULL, cx, NULL, t165);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t167 = GM_LD(gm_b16_8, ((uint8_t *)&t166));
                gm_tbgd14esf0jvi t168;
                GM_ST(uint32_t, (uint8_t *)&t168 + 12, 0);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t168 + 0), t163);
                GM_ST(gm_b16_8, ((uint8_t *)&t168 + 16), t167);
                gm_b0_1 t169 = gm_f_push_k96mobn((void *)NULL, cx, NULL, t162, &t168);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t170 = (void *)((uint8_t *)&F.l5);
            gm_b16_8 t171 = gm_l17;
            gm_tnpifv20irnph t172;
            GM_ST(gm_b16_8, ((uint8_t *)&t172 + 0), t171);
            gm_b16_8 t173 = gm_f_format_cuciug8((void *)NULL, cx, NULL, t172);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&t173));
            gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
            gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&t175));
            gm_b0_1 t177 = gm_f_add_fix_edits_em0b48a((void *)NULL, cx, NULL, t170, t174, t176);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        void * t178 = gm_l0;
        gm_b0_1 t179 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t178, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l5)));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_missing_decl_clause_9p74ovr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, void * a4) {
    struct gm_fr_missing_decl_clause_9p74ovr F;
    void * gm_l0; /* s */
    void * gm_l1; /* h */
    void * gm_l2; /* eref */
    void * gm_l3; /* o */
    void * gm_l4; /* effects */
    uint8_t gm_l6; /* needs_itself */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_tiilmfd16v3fc gm_l9; /* e */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_b16_8 gm_l14; /* args */
    gm_b16_8 gm_l15; /* params */
    gm_b16_8 gm_l16; /* eff */
    gm_b16_8 gm_l17; /* clause */
    gm_tl874t2atnlh3 gm_l18; /* end */
    gm_b16_8 gm_l20; /* text */
    uint64_t gm_l21; /* last */
    uint32_t gm_l22; /* at */
    GM_STACK_CHECK(&F, 1808u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    {
        void * t19 = gm_l1;
        gm_tl874t2atnlh3 t20 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t19) + 80));
        void * t21 = gm_l3;
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)t21));
        gm_tnpifv20irnph t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t22);
        gm_b16_8 t24 = gm_f_format_tv3i6qj_sso7d0d((void *)NULL, cx, NULL, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        gm_t4gut2c9fj1kt t26;
        gm_f_error_s6hn871_sso7d0d((void *)&t26, (void *)NULL, cx, NULL, t20, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t26;
    }
    gm_l6 = ((uint8_t)0);
    void * t27 = gm_l4;
    gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)t27));
    gm_l7 = t28;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t29 = gm_l8;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb1;
            }
            {
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t34 = gm_l8;
                {
                    {
                        memmove(((uint8_t *)&gm_l9), (((uint8_t *)t32) + (uintptr_t)t34 * 24), 24);
                        uint32_t t35 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                        void * t36 = gm_l2;
                        uint32_t t37 = GM_LD(uint32_t, ((uint8_t *)t36));
                        uint8_t t38 = ((t35 == t37));
                        if (t38) {
                            gm_l6 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 403, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l8;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t40;
        }
    }
gm_lb1:;
    {
        {
            uint8_t t41 = gm_l6;
            if (!t41) {
                goto gm_lb7;
            }
            void * t42 = gm_l3;
            gm_t9qkh0rsooc8d t43 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t42) + 16));
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&t43) + 0));
            uint8_t t45 = (uint8_t)(!(t44 == ((uint8_t)2ULL)));
            if (!t45) {
                goto gm_lb7;
            }
            void * t46 = gm_l1;
            uint32_t t47 = GM_LD(uint32_t, ((((uint8_t *)t46) + 80) + 8));
            void * t48 = gm_l1;
            uint32_t t49 = GM_LD(uint32_t, ((((uint8_t *)t48) + 80) + 4));
            uint8_t t50 = (t47 > t49);
            if (!t50) {
                goto gm_lb7;
            }
            {
                gm_trqfvmjtt4sij t51;
                gm_f_list_epvducg_sso7d0d((void *)&t51, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l10 = t51;
            }
            void * t52 = gm_l3;
            gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)t52) + 24));
            gm_l11 = t53;
            gm_l12 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t54 = gm_l12;
                    uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t56 = (t54 < t55);
                    if (!t56) {
                        goto gm_lb8;
                    }
                    {
                        void * t57 = GM_LD(void *, ((uint8_t *)&gm_l11));
                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t t59 = gm_l12;
                        {
                            {
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)t57) + (uintptr_t)t59 * 56), 56);
                                void * t60 = (void *)((uint8_t *)&F.l10);
                                gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                gm_b0_1 t62 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 408, 9);
                        }
gm_lb11:;
                    }
gm_lb10:;
                    uint64_t t63 = gm_l12;
                    uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t64;
                }
            }
gm_lb8:;
            gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
            gm_b16_8 t67;
            GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sg5gdnrith2i6));
            GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(2));
            gm_b16_8 t68 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t66, t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l14 = t68;
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            uint8_t t70 = (t69 > ((uint64_t)0ULL));
            if (t70) {
                gm_b16_8 t71 = gm_l14;
                gm_tnpifv20irnph t72;
                GM_ST(gm_b16_8, ((uint8_t *)&t72 + 0), t71);
                gm_b16_8 t73 = gm_f_format_vjlriis_sso7d0d((void *)NULL, cx, NULL, t72);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&t73));
                gm_l15 = t74;
            } else {
                gm_b16_8 t75;
                GM_ST(void *, (uint8_t *)&t75, (void *)(gm_sho5nuaja1vvf));
                GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(4));
                gm_l15 = t75;
            }
            void * t76 = gm_l0;
            void * t77 = GM_LD(void *, (((uint8_t *)t76) + 1144));
            uint64_t t78 = GM_LD(uint64_t, ((((uint8_t *)t76) + 1144) + 8));
            void * t79 = gm_l2;
            uint32_t t80 = GM_LD(uint32_t, ((uint8_t *)t79));
            if ((uintptr_t)t80 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t80, t78, gm_srcgr2mvgis129a, 411, 16);
            gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)t77) + (uintptr_t)t80 * 56));
            gm_l16 = t81;
            {
                void * t82 = gm_l3;
                gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)t82));
                gm_b16_8 t84 = gm_l15;
                gm_b16_8 t85 = gm_l16;
                void * t86 = gm_l3;
                gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)t86));
                gm_b16_8 t88 = gm_l14;
                gm_tud7oovfvnf43 t89;
                GM_ST(gm_b16_8, ((uint8_t *)&t89 + 0), t83);
                GM_ST(gm_b16_8, ((uint8_t *)&t89 + 16), t84);
                GM_ST(gm_b16_8, ((uint8_t *)&t89 + 32), t85);
                GM_ST(gm_b16_8, ((uint8_t *)&t89 + 48), t87);
                GM_ST(gm_b16_8, ((uint8_t *)&t89 + 64), t88);
                gm_b16_8 t90 = gm_f_format_lcdfep5_sso7d0d((void *)NULL, cx, NULL, &t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l17 = t90;
            }
            void * t91 = (void *)((uint8_t *)&F.l5);
            gm_b16_8 t92;
            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_s7356otkneuq6));
            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(100));
            gm_b0_1 t93 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t91, t92);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t94 = gm_l1;
            uint32_t t95 = GM_LD(uint32_t, (((uint8_t *)t94) + 80));
            void * t96 = gm_l1;
            uint32_t t97 = GM_LD(uint32_t, ((((uint8_t *)t96) + 80) + 8));
            uint32_t x100 = t97;
            uint32_t r98 = (uint32_t)(x100 - ((uint32_t)1ULL)); bool o99 = r98 > x100;
            if (o99) gm_trap("integer overflow in `-`", gm_srcgr2mvgis129a, 415, 51);
            uint32_t t101 = r98;
            void * t102 = gm_l1;
            uint32_t t103 = GM_LD(uint32_t, ((((uint8_t *)t102) + 80) + 8));
            uint32_t x106 = t103;
            uint32_t r104 = (uint32_t)(x106 - ((uint32_t)1ULL)); bool o105 = r104 > x106;
            if (o105) gm_trap("integer overflow in `-`", gm_srcgr2mvgis129a, 415, 70);
            uint32_t t107 = r104;
            gm_tl874t2atnlh3 t108;
            GM_ST(uint32_t, ((uint8_t *)&t108 + 0), t95);
            GM_ST(uint32_t, ((uint8_t *)&t108 + 4), t101);
            GM_ST(uint32_t, ((uint8_t *)&t108 + 8), t107);
            gm_l18 = t108;
            {
                gm_trqfvmjtt4sij t109;
                gm_f_list_jekodor_sso7d0d((void *)&t109, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l19 = t109;
            }
            void * t110 = gm_l0;
            void * t111 = GM_LD(void *, ((uint8_t *)t110));
            void * t112 = GM_LD(void *, ((uint8_t *)t111));
            void * t113 = GM_LD(void *, ((uint8_t *)t112));
            uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)t112) + 8));
            void * t115 = gm_l1;
            uint32_t t116 = GM_LD(uint32_t, (((uint8_t *)t115) + 80));
            if ((uintptr_t)t116 >= (uintptr_t)(t114)) gm_trap_index((uintptr_t)t116, t114, gm_srcgr2mvgis129a, 417, 17);
            gm_b16_8 t117 = GM_LD(gm_b16_8, ((((uint8_t *)t113) + (uintptr_t)t116 * 80) + 16));
            gm_l20 = t117;
            uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)&gm_l18) + 4));
            uint64_t t119 = (uint64_t)t118;
            gm_l21 = t119;
            {
                for (;;) {
                    uint64_t t120 = gm_l21;
                    uint8_t t121 = (t120 > ((uint64_t)0ULL));
                    if (!t121) {
                        goto gm_lb13;
                    }
                    void * t122 = GM_LD(void *, ((uint8_t *)&gm_l20));
                    uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                    uint64_t t124 = gm_l21;
                    uint64_t x127 = t124;
                    uint64_t r125 = (uint64_t)(x127 - ((uint64_t)1ULL)); bool o126 = r125 > x127;
                    if (o126) gm_trap("integer overflow in `-`", gm_srcgr2mvgis129a, 419, 33);
                    uint64_t t128 = r125;
                    if ((uintptr_t)t128 >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)t128, t123, gm_srcgr2mvgis129a, 419, 28);
                    uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)t122) + (uintptr_t)t128 * 1));
                    gm_t2abnvcnt53ot t130;
                    GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)32ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t130 + 1), ((uint8_t)9ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t130 + 2), ((uint8_t)10ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t130 + 3), ((uint8_t)13ULL));
                    uint8_t t131 = 0;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t130) + 0, ((uint8_t *)&t129))) t131 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t130) + 1, ((uint8_t *)&t129))) t131 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t130) + 2, ((uint8_t *)&t129))) t131 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t130) + 3, ((uint8_t *)&t129))) t131 = 1;
                    uint8_t t132 = (uint8_t)(t131);
                    if (!t132) {
                        goto gm_lb13;
                    }
                    {
                        uint64_t t133 = gm_l21;
                        uint64_t x136 = t133;
                        uint64_t r134 = (uint64_t)(x136 - ((uint64_t)1ULL)); bool o135 = r134 > x136;
                        if (o135) gm_trap("integer overflow in `-`", gm_srcgr2mvgis129a, 419, 72);
                        uint64_t t137 = r134;
                        gm_l21 = t137;
                    }
gm_lb15:;
                }
            }
gm_lb13:;
            {
                {
                    uint64_t t138 = gm_l21;
                    uint8_t t139 = (t138 > ((uint64_t)0ULL));
                    if (!t139) {
                        goto gm_lb17;
                    }
                    void * t140 = GM_LD(void *, ((uint8_t *)&gm_l20));
                    uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                    uint64_t t142 = gm_l21;
                    uint64_t x145 = t142;
                    uint64_t r143 = (uint64_t)(x145 - ((uint64_t)1ULL)); bool o144 = r143 > x145;
                    if (o144) gm_trap("integer overflow in `-`", gm_srcgr2mvgis129a, 420, 30);
                    uint64_t t146 = r143;
                    if ((uintptr_t)t146 >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)t146, t141, gm_srcgr2mvgis129a, 420, 25);
                    uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)t140) + (uintptr_t)t146 * 1));
                    gm_tqs5p4n2tq19v t148;
                    GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)44ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t148 + 1), ((uint8_t)123ULL));
                    uint8_t t149 = 0;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t148) + 0, ((uint8_t *)&t147))) t149 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t148) + 1, ((uint8_t *)&t147))) t149 = 1;
                    uint8_t t150 = (uint8_t)(!t149);
                    if (!t150) {
                        goto gm_lb17;
                    }
                    uint64_t t151 = gm_l21;
                    if (!((uint64_t)(t151) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcgr2mvgis129a, 421, 19);
                    uint32_t t152 = (uint32_t)t151;
                    gm_l22 = t152;
                    void * t153 = (void *)((uint8_t *)&F.l19);
                    void * t154 = gm_l1;
                    uint32_t t155 = GM_LD(uint32_t, (((uint8_t *)t154) + 80));
                    uint32_t t156 = gm_l22;
                    uint32_t t157 = gm_l22;
                    gm_tl874t2atnlh3 t158;
                    GM_ST(uint32_t, ((uint8_t *)&t158 + 0), t155);
                    GM_ST(uint32_t, ((uint8_t *)&t158 + 4), t156);
                    GM_ST(uint32_t, ((uint8_t *)&t158 + 8), t157);
                    gm_b16_8 t159;
                    GM_ST(void *, (uint8_t *)&t159, (void *)(gm_sc8o4oaph9gbr));
                    GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(1));
                    gm_tbgd14esf0jvi t160;
                    GM_ST(uint32_t, (uint8_t *)&t160 + 12, 0);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t160 + 0), t158);
                    GM_ST(gm_b16_8, ((uint8_t *)&t160 + 16), t159);
                    gm_b0_1 t161 = gm_f_push_k96mobn_sso7d0d((void *)NULL, cx, NULL, t153, &t160);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb16;
                }
gm_lb17:;
            }
gm_lb16:;
            {
                void * t162 = (void *)((uint8_t *)&F.l19);
                gm_tl874t2atnlh3 t163 = gm_l18;
                gm_b16_8 t164 = gm_l17;
                gm_tnpifv20irnph t165;
                GM_ST(gm_b16_8, ((uint8_t *)&t165 + 0), t164);
                gm_b16_8 t166 = gm_f_format_2jvuiro_sso7d0d((void *)NULL, cx, NULL, t165);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t167 = GM_LD(gm_b16_8, ((uint8_t *)&t166));
                gm_tbgd14esf0jvi t168;
                GM_ST(uint32_t, (uint8_t *)&t168 + 12, 0);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t168 + 0), t163);
                GM_ST(gm_b16_8, ((uint8_t *)&t168 + 16), t167);
                gm_b0_1 t169 = gm_f_push_k96mobn_sso7d0d((void *)NULL, cx, NULL, t162, &t168);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t170 = (void *)((uint8_t *)&F.l5);
            gm_b16_8 t171 = gm_l17;
            gm_tnpifv20irnph t172;
            GM_ST(gm_b16_8, ((uint8_t *)&t172 + 0), t171);
            gm_b16_8 t173 = gm_f_format_cuciug8_sso7d0d((void *)NULL, cx, NULL, t172);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&t173));
            gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
            gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&t175));
            gm_b0_1 t177 = gm_f_add_fix_edits_em0b48a_sso7d0d((void *)NULL, cx, NULL, t170, t174, t176);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        void * t178 = gm_l0;
        gm_b0_1 t179 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t178, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l5)));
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
extern __attribute__((aligned(4))) uint8_t gm_f_template_instance_is_ovv1pcj(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
extern __attribute__((aligned(4))) uint8_t gm_f_template_instance_is_ovv1pcj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_template_map_lfm02i0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_template_map_lfm02i0 F;
    void * gm_l0; /* tpl */
    gm_b16_8 gm_l1; /* args */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    uint32_t gm_l6; /* p */
    GM_STACK_CHECK(&F, 349u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tn68el8d14vku gm_l7;
    gm_trqfvmjtt4sij t7;
    gm_f_list_oalq03d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t7;
    void * t8 = gm_l0;
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)t8));
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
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
                uint64_t t14 = gm_l4;
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t17 = gm_l4;
                uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)t15) + (uintptr_t)t17 * 4));
                gm_tn68el8d14vku t19;
                GM_ST(uint32_t, (uint8_t *)&t19 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t19 + 0), t14);
                GM_ST(uint32_t, ((uint8_t *)&t19 + 8), t18);
                gm_l7 = t19;
                {
                    {
                        uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                        gm_l5 = t20;
                        uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 8));
                        gm_l6 = t21;
                        void * t22 = (void *)((uint8_t *)&F.l2);
                        uint32_t t23 = gm_l6;
                        void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t26 = gm_l5;
                        if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srcgr2mvgis129a, 175, 77);
                        gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
                        gm_tplpbqf3duvn3 t28;
                        GM_ST(uint32_t, ((uint8_t *)&t28 + 0), t23);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t28 + 4), t27);
                        gm_b0_1 t29 = gm_f_push_h69n5fi((void *)NULL, cx, NULL, t22, t28);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 175, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l4;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t31;
        }
    }
gm_lb1:;
    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_template_map_lfm02i0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_template_map_lfm02i0 F;
    void * gm_l0; /* tpl */
    gm_b16_8 gm_l1; /* args */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    uint32_t gm_l6; /* p */
    GM_STACK_CHECK(&F, 349u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tn68el8d14vku gm_l7;
    gm_trqfvmjtt4sij t7;
    gm_f_list_oalq03d_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t7;
    void * t8 = gm_l0;
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)t8));
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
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
                uint64_t t14 = gm_l4;
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t17 = gm_l4;
                uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)t15) + (uintptr_t)t17 * 4));
                gm_tn68el8d14vku t19;
                GM_ST(uint32_t, (uint8_t *)&t19 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t19 + 0), t14);
                GM_ST(uint32_t, ((uint8_t *)&t19 + 8), t18);
                gm_l7 = t19;
                {
                    {
                        uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                        gm_l5 = t20;
                        uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 8));
                        gm_l6 = t21;
                        void * t22 = (void *)((uint8_t *)&F.l2);
                        uint32_t t23 = gm_l6;
                        void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t26 = gm_l5;
                        if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srcgr2mvgis129a, 175, 77);
                        gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
                        gm_tplpbqf3duvn3 t28;
                        GM_ST(uint32_t, ((uint8_t *)&t28 + 0), t23);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t28 + 4), t27);
                        gm_b0_1 t29 = gm_f_push_h69n5fi_sso7d0d((void *)NULL, cx, NULL, t22, t28);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcgr2mvgis129a, 175, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l4;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t31;
        }
    }
gm_lb1:;
    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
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
inline __attribute__((aligned(4))) uint8_t gm_f_template_probe_is_d1ep4c6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_template_probe_is_d1ep4c6 F;
    void * gm_l0; /* s */
    void * gm_l1; /* tpl */
    void * gm_l2; /* eref */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_b16_8 gm_l4; /* args */
    gm_b16_8 gm_l5; /* map */
    gm_tiilmfd16v3fc gm_l6; /* inst */
    GM_STACK_CHECK(&F, 390u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_th2lqbo77pvsc gm_l7;
    void * t2 = gm_l1;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)t2) + 16));
    void * t4 = gm_l2;
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)t4));
    uint8_t t6 = (!(t3 == t5));
    if (t6) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t7 = gm_l0;
        void * t8 = gm_l1;
        gm_t88rcucg1b7uk t9 = gm_l3;
        gm_f_handler_template_args_dlm07kb((void *)&gm_l7, (void *)NULL, cx, NULL, t7, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
    if (t10) {
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
        gm_l4 = t11;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t12 = gm_l1;
    gm_b16_8 t13 = gm_l4;
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
    gm_b16_8 t15 = gm_f_template_map_lfm02i0((void *)NULL, cx, NULL, t12, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t15;
    void * t16 = gm_l0;
    void * t17 = gm_l1;
    gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t17) + 40));
    gm_b16_8 t19 = gm_l5;
    gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
    gm_t88rcucg1b7uk t21 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t16, t18, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t22 = gm_l3;
    uint8_t t23 = (!gm_eq9m6mvtmgde(((uint8_t *)&t21), ((uint8_t *)&t22)));
    if (t23) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t24 = gm_l0;
        void * t25 = gm_l1;
        void * t26 = (void *)(((uint8_t *)t25) + 16);
        gm_b16_8 t27 = gm_l5;
        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
        gm_tiilmfd16v3fc t29;
        gm_f_subst_eref_kf9o1q5((void *)&t29, (void *)NULL, cx, NULL, t24, t26, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t29;
    }
    void * t30 = (void *)((uint8_t *)&gm_l6);
    void * t31 = gm_l2;
    int32_t t32 = gm_f_cmp_ref_8ntrqll(t30, t31);
    uint8_t t33 = ((t32 == ((int32_t)0LL)));
    F.ret = t33;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_template_probe_is_d1ep4c6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_template_probe_is_d1ep4c6 F;
    void * gm_l0; /* s */
    void * gm_l1; /* tpl */
    void * gm_l2; /* eref */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_b16_8 gm_l4; /* args */
    gm_b16_8 gm_l5; /* map */
    gm_tiilmfd16v3fc gm_l6; /* inst */
    GM_STACK_CHECK(&F, 390u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_th2lqbo77pvsc gm_l7;
    void * t2 = gm_l1;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)t2) + 16));
    void * t4 = gm_l2;
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)t4));
    uint8_t t6 = (!(t3 == t5));
    if (t6) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t7 = gm_l0;
        void * t8 = gm_l1;
        gm_t88rcucg1b7uk t9 = gm_l3;
        gm_f_handler_template_args_dlm07kb_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t7, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
    if (t10) {
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
        gm_l4 = t11;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t12 = gm_l1;
    gm_b16_8 t13 = gm_l4;
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
    gm_b16_8 t15 = gm_f_template_map_lfm02i0_sso7d0d((void *)NULL, cx, NULL, t12, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t15;
    void * t16 = gm_l0;
    void * t17 = gm_l1;
    gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t17) + 40));
    gm_b16_8 t19 = gm_l5;
    gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
    gm_t88rcucg1b7uk t21 = gm_f_subst_a2s1mb3_sso7d0d((void *)NULL, cx, NULL, t16, t18, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t22 = gm_l3;
    uint8_t t23 = (!gm_eq9m6mvtmgde(((uint8_t *)&t21), ((uint8_t *)&t22)));
    if (t23) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t24 = gm_l0;
        void * t25 = gm_l1;
        void * t26 = (void *)(((uint8_t *)t25) + 16);
        gm_b16_8 t27 = gm_l5;
        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
        gm_tiilmfd16v3fc t29;
        gm_f_subst_eref_kf9o1q5_sso7d0d((void *)&t29, (void *)NULL, cx, NULL, t24, t26, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t29;
    }
    void * t30 = (void *)((uint8_t *)&gm_l6);
    void * t31 = gm_l2;
    int32_t t32 = gm_f_cmp_ref_8ntrqll(t30, t31);
    uint8_t t33 = ((t32 == ((int32_t)0LL)));
    F.ret = t33;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
