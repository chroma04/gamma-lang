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
typedef struct gm_csc7lc6jlkqkuq { uint64_t f0; uint64_t f1; } gm_csc7lc6jlkqkuq;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { uint8_t a[8]; } gm_t2doi72kmmlil;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t2doi72kmmlil) == 8 && _Alignof(gm_t2doi72kmmlil) == 1 && offsetof(gm_t2doi72kmmlil, a) == 0, "layout of `[8]u8`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 a[1]; } gm_tpmdr2hmdhsqr;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; uint8_t v1; } f1; } gm_t1ec8br9ddkav;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; } f1; } gm_tcfa6l7reoosn;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpmdr2hmdhsqr) == 16 && _Alignof(gm_tpmdr2hmdhsqr) == 8 && offsetof(gm_tpmdr2hmdhsqr, a) == 0, "layout of `[1]string`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_t1ec8br9ddkav) == 32 && _Alignof(gm_t1ec8br9ddkav) == 8 && offsetof(gm_t1ec8br9ddkav, f0) == 0 && offsetof(gm_t1ec8br9ddkav, f1) == 8, "layout of `Flow!bool`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tcfa6l7reoosn) == 32 && _Alignof(gm_tcfa6l7reoosn) == 8 && offsetof(gm_tcfa6l7reoosn, f0) == 0 && offsetof(gm_tcfa6l7reoosn, f1) == 8, "layout of `Flow!()`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
struct gm_fr_copy_from_f7j6p05 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_tq06jtm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_2p7d2kv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_46el73v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_u64_tgpb2vh {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_htv6093 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_fufbgf7 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mark_kpppm1j {
    gm_frame h;
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_opt_inner_q4ga84u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_push_rluch9r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rd_word_8flcq6o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_regrow_bslikk9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_release_jn5kqdi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tmp_8k6u9c9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_truncate_j7f0pmi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unsupported_70vvk1e {
    gm_frame h;
    gm_t76123gfet73g ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_vector_builtin_3fn933h {
    gm_frame h;
    gm_trqfvmjtt4sij l23; /* args */
    gm_trqfvmjtt4sij l56; /* args */
    gm_tcfa6l7reoosn ret;
};
__attribute__((aligned(4))) void gm_f_apply_builtin_41dffti(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7);
__attribute__((aligned(4))) void gm_f_binop_nrsq3mp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_ts6oqppjh0ba3 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7, gm_b16_8 a8);
__attribute__((aligned(4))) void gm_f_cmp_op_mflafbf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_ts6oqppjh0ba3 a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_convert_is6an2k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_deinit_tq06jtm(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2p7d2kv(void);
__attribute__((aligned(4))) void gm_f_equal_e5vf82h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46el73v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_get_uint_bq8c4b7(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t15hmfia7l7vj gm_f_lane_scalar_hgnqjfe(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) void gm_f_list_fufbgf7(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_make_some_tvb9ubk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0);
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_opt_inner_q4ga84u(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rluch9r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_put_uint_cddin99(void * a0, gm_b16_8 a1, unsigned __int128 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bslikk9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b16_8 gm_f_tmp_next_dalgo1f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_trap_qh84l9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_truncate_j7f0pmi(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_unsupported_70vvk1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) void gm_f_vector_builtin_3fn933h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7);
extern const uint8_t gm_s1tv0n9hk7497[58];
extern const uint8_t gm_s4lpfn3di4rp9[66];
extern const uint8_t gm_s5e5797b1jurs[20];
extern const uint8_t gm_scqqkvgm1j3cs[65];
extern const uint8_t gm_slnkfiltk5b43[57];
extern const uint8_t gm_sm94b3smoinpd[60];
extern const uint8_t gm_smsrao7h22muv[61];
extern const uint8_t gm_so6lu2e8ofi9v[69];
extern const uint8_t gm_spnr4ftjbm9m9[61];
extern const uint8_t gm_spqlqjii789ln[57];
extern const uint8_t gm_sqofr58g480ri[39];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcnqtpfma6qe4a[];
extern const char gm_srcns60k96jj1mt[];
extern const char gm_srcpit8mdn0781q[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ssvci9220kuoj[45];
extern const gm_tmpl gm_tplav8bdvvt8rem;
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_copy_from_f7j6p05 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* src */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t4 = ((t2 == t3));
        if (t4) {
        } else {
            gm_b16_8 t5;
            GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sqofr58g480ri));
            GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(38));
            { gm_buf mb = {0}; size_t ml = GM_LD(uintptr_t, ((uint8_t *)&t5) + 8); const uint8_t *mp = GM_LD(void *, ((uint8_t *)&t5)); if (ml == 16 && memcmp(mp, "assertion failed", 16) == 0) gm_buf_push(&mb, mp, ml); else { gm_buf_push(&mb, "assertion failed: ", 18); gm_buf_push(&mb, mp, ml); } gm_trap_bytes(mb.data, mb.len, gm_srcc24pnihhgkug, 24, 5); }
        }
    }
    gm_b16_8 t6 = gm_l0;
    gm_b16_8 t7 = gm_l1;
    if (GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(void *, ((uint8_t *)&t7)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) * 1);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_deinit_tq06jtm(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_tq06jtm F;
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
    gm_b16_8 t21 = gm_f_empty_slice_2p7d2kv();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2p7d2kv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_2p7d2kv F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fill_abmf5g5 F;
    gm_b16_8 gm_l0; /* s */
    uint8_t gm_l1; /* x */
    void * gm_l2; /* p */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = GM_LD(void *, ((uint8_t *)&gm_l0));
    gm_l2 = t7;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l3 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l4;
            uint64_t t10 = gm_l3;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l4;
                        gm_l5 = t12;
                        void * t13 = gm_l2;
                        uint64_t t14 = gm_l5;
                        uint8_t t15 = gm_l1;
                        GM_ST(uint8_t, (((uint8_t *)t13) + (uintptr_t)t14 * 1), t15);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcc24pnihhgkug, 18, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t16 = gm_l4;
            uint64_t t17 = (uint64_t)((uint64_t)t16 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t17;
        }
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46el73v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_46el73v F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slnkfiltk5b43));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(56));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplav8bdvvt8rem), t3);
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
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_u64_tgpb2vh F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = (t2 <= ((uint64_t)8ULL));
    if (t3) {
        void * t4 = gm_l0;
        gm_b16_8 t5 = gm_l1;
        uint64_t t6 = gm_f_rd_word_8flcq6o(t4, t5);
        gm_l2 = t6;
    } else {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l1;
        unsigned __int128 t9 = gm_f_get_uint_bq8c4b7(t7, t8);
        uint64_t t10 = (uint64_t)t9;
        gm_l2 = t10;
    }
    uint64_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_htv6093 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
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
inline __attribute__((aligned(4))) void gm_f_list_fufbgf7(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fufbgf7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_2p7d2kv();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mark_kpppm1j F;
    void * gm_l0; /* m */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 288) + 40));
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 288) + 48));
    gm_t2lqu8jsj511d t6;
    GM_ST(uint64_t, ((uint8_t *)&t6 + 0), t3);
    GM_ST(uint64_t, ((uint8_t *)&t6 + 8), t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
gm_fprop:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
}
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_opt_inner_q4ga84u(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_opt_inner_q4ga84u F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* inner */
    GM_STACK_CHECK_SHALLOW(&F, 114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_t88rcucg1b7uk gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    {
        {
            void * t4 = gm_l0;
            gm_t88rcucg1b7uk t5 = gm_l1;
            gm_f_kind_htv6093((void *)&gm_l4, t4, GM_CONV(gm_csguankko4lmhd, t5));
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)13ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t8 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            gm_t88rcucg1b7uk t9 = gm_l2;
            gm_l3 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        gm_t88rcucg1b7uk t10 = gm_l1;
        F.ret = t10;
        goto gm_fret;
        gm_l3 = GM_ZERO(gm_t88rcucg1b7uk);
    }
gm_lb1:;
    gm_t88rcucg1b7uk t11 = gm_l3;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
gm_fprop:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rluch9r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_rluch9r F;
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
        gm_b16_8 t9 = gm_f_empty_slice_2p7d2kv();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_bslikk9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_rd_word_8flcq6o F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    uint64_t gm_l3; /* i */
    uint64_t gm_l4; /* v */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* x */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t10 = gm_l0;
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 17));
    if (t11) {
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t13 = ((t12 == ((uint64_t)8ULL)));
        if (t13) {
            void * t14 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t15, gm_srcnqtpfma6qe4a, 314, 36);
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t17 = (uint64_t)t16;
            void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t19, gm_srcnqtpfma6qe4a, 314, 49);
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t21 = (uint64_t)t20;
            unsigned __int128 n22 = (unsigned __int128)((uint64_t)8ULL);
            if (n22 >= 64) gm_trap_shift((uint64_t)n22, "u64", gm_srcnqtpfma6qe4a, 314, 45);
            uint64_t r23 = (uint64_t)((uint64_t)t21 << (int)n22);
            bool o24 = (uint64_t)(r23 >> (int)n22) != t21;
            if (o24) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 45);
            uint64_t t25 = r23;
            uint64_t t26 = (uint64_t)(t17 | t25);
            void * t27 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t28, gm_srcnqtpfma6qe4a, 314, 68);
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t27) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t30 = (uint64_t)t29;
            unsigned __int128 n31 = (unsigned __int128)((uint64_t)16ULL);
            if (n31 >= 64) gm_trap_shift((uint64_t)n31, "u64", gm_srcnqtpfma6qe4a, 314, 64);
            uint64_t r32 = (uint64_t)((uint64_t)t30 << (int)n31);
            bool o33 = (uint64_t)(r32 >> (int)n31) != t30;
            if (o33) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 64);
            uint64_t t34 = r32;
            uint64_t t35 = (uint64_t)(t26 | t34);
            void * t36 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t37, gm_srcnqtpfma6qe4a, 314, 88);
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)t36) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t39 = (uint64_t)t38;
            unsigned __int128 n40 = (unsigned __int128)((uint64_t)24ULL);
            if (n40 >= 64) gm_trap_shift((uint64_t)n40, "u64", gm_srcnqtpfma6qe4a, 314, 84);
            uint64_t r41 = (uint64_t)((uint64_t)t39 << (int)n40);
            bool o42 = (uint64_t)(r41 >> (int)n40) != t39;
            if (o42) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 84);
            uint64_t t43 = r41;
            uint64_t t44 = (uint64_t)(t35 | t43);
            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t46, gm_srcnqtpfma6qe4a, 314, 108);
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t45) + (uintptr_t)((uint64_t)4ULL) * 1));
            uint64_t t48 = (uint64_t)t47;
            unsigned __int128 n49 = (unsigned __int128)((uint64_t)32ULL);
            if (n49 >= 64) gm_trap_shift((uint64_t)n49, "u64", gm_srcnqtpfma6qe4a, 314, 104);
            uint64_t r50 = (uint64_t)((uint64_t)t48 << (int)n49);
            bool o51 = (uint64_t)(r50 >> (int)n49) != t48;
            if (o51) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 104);
            uint64_t t52 = r50;
            uint64_t t53 = (uint64_t)(t44 | t52);
            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t55, gm_srcnqtpfma6qe4a, 314, 128);
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t54) + (uintptr_t)((uint64_t)5ULL) * 1));
            uint64_t t57 = (uint64_t)t56;
            unsigned __int128 n58 = (unsigned __int128)((uint64_t)40ULL);
            if (n58 >= 64) gm_trap_shift((uint64_t)n58, "u64", gm_srcnqtpfma6qe4a, 314, 124);
            uint64_t r59 = (uint64_t)((uint64_t)t57 << (int)n58);
            bool o60 = (uint64_t)(r59 >> (int)n58) != t57;
            if (o60) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 124);
            uint64_t t61 = r59;
            uint64_t t62 = (uint64_t)(t53 | t61);
            void * t63 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t64, gm_srcnqtpfma6qe4a, 314, 148);
            uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)t63) + (uintptr_t)((uint64_t)6ULL) * 1));
            uint64_t t66 = (uint64_t)t65;
            unsigned __int128 n67 = (unsigned __int128)((uint64_t)48ULL);
            if (n67 >= 64) gm_trap_shift((uint64_t)n67, "u64", gm_srcnqtpfma6qe4a, 314, 144);
            uint64_t r68 = (uint64_t)((uint64_t)t66 << (int)n67);
            bool o69 = (uint64_t)(r68 >> (int)n67) != t66;
            if (o69) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 144);
            uint64_t t70 = r68;
            uint64_t t71 = (uint64_t)(t62 | t70);
            void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t73, gm_srcnqtpfma6qe4a, 314, 168);
            uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)t72) + (uintptr_t)((uint64_t)7ULL) * 1));
            uint64_t t75 = (uint64_t)t74;
            unsigned __int128 n76 = (unsigned __int128)((uint64_t)56ULL);
            if (n76 >= 64) gm_trap_shift((uint64_t)n76, "u64", gm_srcnqtpfma6qe4a, 314, 164);
            uint64_t r77 = (uint64_t)((uint64_t)t75 << (int)n76);
            bool o78 = (uint64_t)(r77 >> (int)n76) != t75;
            if (o78) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 314, 164);
            uint64_t t79 = r77;
            uint64_t t80 = (uint64_t)(t71 | t79);
            F.ret = t80;
            goto gm_fret;
        }
        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t82 = ((t81 == ((uint64_t)4ULL)));
        if (t82) {
            void * t83 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t84, gm_srcnqtpfma6qe4a, 315, 36);
            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)t83) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t86 = (uint64_t)t85;
            void * t87 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t88, gm_srcnqtpfma6qe4a, 315, 49);
            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)t87) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t90 = (uint64_t)t89;
            unsigned __int128 n91 = (unsigned __int128)((uint64_t)8ULL);
            if (n91 >= 64) gm_trap_shift((uint64_t)n91, "u64", gm_srcnqtpfma6qe4a, 315, 45);
            uint64_t r92 = (uint64_t)((uint64_t)t90 << (int)n91);
            bool o93 = (uint64_t)(r92 >> (int)n91) != t90;
            if (o93) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 315, 45);
            uint64_t t94 = r92;
            uint64_t t95 = (uint64_t)(t86 | t94);
            void * t96 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t97)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t97, gm_srcnqtpfma6qe4a, 315, 68);
            uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)t96) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t99 = (uint64_t)t98;
            unsigned __int128 n100 = (unsigned __int128)((uint64_t)16ULL);
            if (n100 >= 64) gm_trap_shift((uint64_t)n100, "u64", gm_srcnqtpfma6qe4a, 315, 64);
            uint64_t r101 = (uint64_t)((uint64_t)t99 << (int)n100);
            bool o102 = (uint64_t)(r101 >> (int)n100) != t99;
            if (o102) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 315, 64);
            uint64_t t103 = r101;
            uint64_t t104 = (uint64_t)(t95 | t103);
            void * t105 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t106, gm_srcnqtpfma6qe4a, 315, 88);
            uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)t105) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t108 = (uint64_t)t107;
            unsigned __int128 n109 = (unsigned __int128)((uint64_t)24ULL);
            if (n109 >= 64) gm_trap_shift((uint64_t)n109, "u64", gm_srcnqtpfma6qe4a, 315, 84);
            uint64_t r110 = (uint64_t)((uint64_t)t108 << (int)n109);
            bool o111 = (uint64_t)(r110 >> (int)n109) != t108;
            if (o111) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 315, 84);
            uint64_t t112 = r110;
            uint64_t t113 = (uint64_t)(t104 | t112);
            F.ret = t113;
            goto gm_fret;
        }
        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t115 = ((t114 == ((uint64_t)1ULL)));
        if (t115) {
            void * t116 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t117, gm_srcnqtpfma6qe4a, 316, 36);
            uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)t116) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t119 = (uint64_t)t118;
            F.ret = t119;
            goto gm_fret;
        }
        uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t121 = ((t120 == ((uint64_t)2ULL)));
        if (t121) {
            void * t122 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t123, gm_srcnqtpfma6qe4a, 317, 36);
            uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)t122) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t125 = (uint64_t)t124;
            void * t126 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t127, gm_srcnqtpfma6qe4a, 317, 49);
            uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)t126) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t129 = (uint64_t)t128;
            unsigned __int128 n130 = (unsigned __int128)((uint64_t)8ULL);
            if (n130 >= 64) gm_trap_shift((uint64_t)n130, "u64", gm_srcnqtpfma6qe4a, 317, 45);
            uint64_t r131 = (uint64_t)((uint64_t)t129 << (int)n130);
            bool o132 = (uint64_t)(r131 >> (int)n130) != t129;
            if (o132) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 317, 45);
            uint64_t t133 = r131;
            uint64_t t134 = (uint64_t)(t125 | t133);
            F.ret = t134;
            goto gm_fret;
        }
        gm_l2 = ((uint64_t)0ULL);
        uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l3 = t135;
        {
            for (;;) {
                uint64_t t136 = gm_l3;
                uint8_t t137 = (t136 > ((uint64_t)0ULL));
                if (!t137) {
                    goto gm_lb1;
                }
                {
                    uint64_t t138 = gm_l3;
                    uint64_t x141 = t138;
                    uint64_t r139 = (uint64_t)(x141 - ((uint64_t)1ULL)); bool o140 = r139 > x141;
                    if (o140) gm_trap("integer overflow in `-`", gm_srcnqtpfma6qe4a, 321, 13);
                    uint64_t t142 = r139;
                    gm_l3 = t142;
                    uint64_t t143 = gm_l2;
                    unsigned __int128 n144 = (unsigned __int128)((uint64_t)8ULL);
                    if (n144 >= 64) gm_trap_shift((uint64_t)n144, "u64", gm_srcnqtpfma6qe4a, 322, 18);
                    uint64_t r145 = (uint64_t)((uint64_t)t143 << (int)n144);
                    bool o146 = (uint64_t)(r145 >> (int)n144) != t143;
                    if (o146) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 322, 18);
                    uint64_t t147 = r145;
                    void * t148 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t150 = gm_l3;
                    if ((uintptr_t)t150 >= (uintptr_t)(t149)) gm_trap_index((uintptr_t)t150, t149, gm_srcnqtpfma6qe4a, 322, 32);
                    uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)t148) + (uintptr_t)t150 * 1));
                    uint64_t t152 = (uint64_t)t151;
                    uint64_t t153 = (uint64_t)(t147 | t152);
                    gm_l2 = t153;
                }
gm_lb3:;
            }
        }
gm_lb1:;
        uint64_t t154 = gm_l2;
        F.ret = t154;
        goto gm_fret;
    }
    gm_l4 = ((uint64_t)0ULL);
    gm_b16_8 t155 = gm_l1;
    gm_l5 = t155;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t156 = gm_l6;
            uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t158 = (t156 < t157);
            if (!t158) {
                goto gm_lb4;
            }
            {
                void * t159 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t161 = gm_l6;
                {
                    {
                        uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)t159) + (uintptr_t)t161 * 1));
                        gm_l7 = t162;
                        uint64_t t163 = gm_l4;
                        unsigned __int128 n164 = (unsigned __int128)((uint64_t)8ULL);
                        if (n164 >= 64) gm_trap_shift((uint64_t)n164, "u64", gm_srcnqtpfma6qe4a, 327, 23);
                        uint64_t r165 = (uint64_t)((uint64_t)t163 << (int)n164);
                        bool o166 = (uint64_t)(r165 >> (int)n164) != t163;
                        if (o166) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 23);
                        uint64_t t167 = r165;
                        uint8_t t168 = gm_l7;
                        uint64_t t169 = (uint64_t)t168;
                        uint64_t t170 = (uint64_t)(t167 | t169);
                        gm_l4 = t170;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcnqtpfma6qe4a, 327, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t171 = gm_l6;
            uint64_t t172 = (uint64_t)((uint64_t)t171 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t172;
        }
    }
gm_lb4:;
    uint64_t t173 = gm_l4;
    F.ret = t173;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bslikk9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_bslikk9 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_release_jn5kqdi F;
    void * gm_l0; /* m */
    gm_t2lqu8jsj511d gm_l1; /* mk */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t2lqu8jsj511d, a1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    GM_ST(uint64_t, ((((uint8_t *)t2) + 288) + 40), t3);
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    GM_ST(uint64_t, ((((uint8_t *)t4) + 288) + 48), t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_tmp_8k6u9c9 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* n */
    void * gm_l2; /* sc */
    gm_b16_8 gm_l3; /* chunk */
    uint64_t gm_l4; /* base */
    uint64_t gm_l5; /* top */
    uint64_t gm_l6; /* size */
    gm_b16_8 gm_l7; /* b */
    GM_STACK_CHECK(&F, 524u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 288);
    gm_l2 = t3;
    void * t4 = gm_l2;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t4) + 8));
    void * t7 = gm_l2;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 40));
    if ((uintptr_t)t8 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t8, t6, gm_srcpit8mdn0781q, 391, 14);
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t5) + (uintptr_t)t8 * 16));
    gm_l3 = t9;
    void * t10 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t11 = (uintptr_t)t10;
    gm_l4 = t11;
    uint64_t t12 = gm_l4;
    void * t13 = gm_l2;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 48));
    uint64_t r15; bool o16 = __builtin_add_overflow(t12, t14, &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 395, 14);
    uint64_t t17 = r15;
    uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)7ULL), &r18);
    if (o19) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 395, 14);
    uint64_t t20 = r18;
    uint64_t t21 = gm_f_us_cuv01fp(((uint64_t)7ULL));
    uint64_t t22 = (uint64_t)~t21;
    uint64_t t23 = (uint64_t)(t20 & t22);
    uint64_t t24 = gm_l4;
    uint64_t x27 = t23;
    uint64_t r25 = (uint64_t)(x27 - t24); bool o26 = r25 > x27;
    if (o26) gm_trap("integer overflow in `-`", gm_srcpit8mdn0781q, 395, 12);
    uint64_t t28 = r25;
    gm_l5 = t28;
    uint64_t t29 = gm_l1;
    uint64_t t30 = gm_f_us_cuv01fp(t29);
    gm_l6 = t30;
    uint64_t t31 = gm_l1;
    uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
    if (t32) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint64_t t33 = gm_l5;
        uint64_t t34 = gm_l6;
        uint64_t r35; bool o36 = __builtin_add_overflow(t33, t34, &r35);
        if (o36) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 397, 18);
        uint64_t t37 = r35;
        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t39 = (t37 > t38);
        gm_l8 = t39;
    }
    uint8_t t40 = gm_l8;
    if (t40) {
        void * t41 = gm_l0;
        uint64_t t42 = gm_l1;
        gm_b16_8 t43 = gm_f_tmp_next_dalgo1f((void *)NULL, cx, NULL, t41, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t43;
        goto gm_fret;
    }
    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t46 = gm_l5;
    uint64_t t47 = gm_l5;
    uint64_t t48 = gm_l6;
    uint64_t r49; bool o50 = __builtin_add_overflow(t47, t48, &r49);
    if (o50) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 398, 21);
    uint64_t t51 = r49;
    uint64_t t52 = (uintptr_t)t46;
    uint64_t t53 = (uintptr_t)t51;
    if (t52 > t53 || t53 > (uintptr_t)t45) gm_trap_slice(t52, t53, t45, gm_srcpit8mdn0781q, 398, 10);
    uint64_t t54 = ((uintptr_t)t51) - (uintptr_t)t46;
    gm_b16_8 t55;
    GM_ST(void *, (uint8_t *)&t55, (void *)(((uint8_t *)t44 + (uintptr_t)t46 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(t54));
    gm_l7 = t55;
    void * t56 = gm_l2;
    uint64_t t57 = gm_l5;
    uint64_t t58 = gm_l6;
    uint64_t r59; bool o60 = __builtin_add_overflow(t57, t58, &r59);
    if (o60) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 399, 14);
    uint64_t t61 = r59;
    GM_ST(uint64_t, (((uint8_t *)t56) + 48), t61);
    gm_b16_8 t62 = gm_l7;
    gm_f_fill_abmf5g5(t62, ((uint8_t)0ULL));
    gm_b16_8 t63 = gm_l7;
    F.ret = t63;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_truncate_j7f0pmi(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_j7f0pmi F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
inline __attribute__((aligned(4))) void gm_f_unsupported_70vvk1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_70vvk1e F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_tnpifv20irnph t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
    gm_b16_8 t6 = gm_f_format_46el73v((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_f_trap_qh84l9d((void *)&(*(gm_t76123gfet73g *)gm_out), (void *)NULL, cx, NULL, t2, t3, t7);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_us_cuv01fp F;
    uint64_t gm_l0; /* x */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_vector_builtin_3fn933h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7) {
    struct gm_fr_vector_builtin_3fn933h F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t15hmfia7l7vj gm_l2; /* op */
    gm_t88rcucg1b7uk gm_l3; /* res_ty */
    gm_t88rcucg1b7uk gm_l4; /* t0 */
    gm_t88rcucg1b7uk gm_l5; /* t1 */
    gm_b16_8 gm_l6; /* v */
    gm_b16_8 gm_l7; /* dst */
    uint64_t gm_l8; /* n */
    gm_t88rcucg1b7uk gm_l9; /* lane */
    uint64_t gm_l10; /* sz */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    gm_b16_8 gm_l14; /* x */
    gm_b16_8 gm_l15; /* y */
    uint8_t gm_l16; /* r */
    uint64_t gm_l17; /* n */
    gm_t88rcucg1b7uk gm_l18; /* lane */
    uint64_t gm_l19; /* sz */
    gm_t2lqu8jsj511d gm_l20; /* mk */
    gm_b16_8 gm_l21; /* acc */
    gm_b16_8 gm_l22; /* next */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* i */
    gm_b16_8 gm_l27; /* x */
    gm_t15hmfia7l7vj gm_l28; /* scalar */
    uint8_t gm_l29; /* r */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint8_t gm_l32; /* x */
    uint8_t gm_l33; /* r */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint8_t gm_l36; /* x */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* i */
    uint8_t gm_l40; /* x */
    gm_t2doi72kmmlil gm_l41; /* b */
    uint64_t gm_l42; /* c */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint8_t gm_l45; /* x */
    uint64_t gm_l46; /* n */
    gm_t88rcucg1b7uk gm_l47; /* lane */
    uint64_t gm_l48; /* sz */
    uint64_t gm_l49; /* <tmp> */
    uint64_t gm_l50; /* <tmp> */
    uint64_t gm_l51; /* i */
    uint64_t gm_l52; /* n */
    gm_t88rcucg1b7uk gm_l53; /* lane */
    uint64_t gm_l54; /* sz */
    gm_t15hmfia7l7vj gm_l55; /* scalar */
    uint64_t gm_l57; /* <tmp> */
    uint64_t gm_l58; /* <tmp> */
    uint64_t gm_l59; /* i */
    gm_b16_8 gm_l60; /* <tmp> */
    uint64_t gm_l61; /* <tmp> */
    gm_b16_8 gm_l62; /* x */
    uint64_t gm_l63; /* n */
    gm_t88rcucg1b7uk gm_l64; /* from */
    gm_t88rcucg1b7uk gm_l65; /* to */
    uint64_t gm_l66; /* fsz */
    uint64_t gm_l67; /* tsz */
    gm_t15hmfia7l7vj gm_l68; /* how */
    uint64_t gm_l69; /* <tmp> */
    uint64_t gm_l70; /* <tmp> */
    uint64_t gm_l71; /* i */
    gm_t9qkh0rsooc8d gm_l72; /* lop */
    uint64_t gm_l73; /* n */
    gm_t88rcucg1b7uk gm_l74; /* from */
    gm_t88rcucg1b7uk gm_l75; /* to */
    uint64_t gm_l76; /* fsz */
    uint64_t gm_l77; /* tsz */
    gm_t15hmfia7l7vj gm_l78; /* scalar */
    uint64_t gm_l79; /* <tmp> */
    uint64_t gm_l80; /* <tmp> */
    uint64_t gm_l81; /* i */
    gm_b16_8 gm_l82; /* x */
    gm_b16_8 gm_l83; /* d */
    gm_tpmdr2hmdhsqr gm_l84; /* args */
    uint8_t gm_l85; /* nv */
    uint64_t gm_l86; /* n */
    gm_t88rcucg1b7uk gm_l87; /* lane */
    uint64_t gm_l88; /* sz */
    uint64_t gm_l89; /* ops */
    uint64_t gm_l90; /* <tmp> */
    uint64_t gm_l91; /* <tmp> */
    uint64_t gm_l92; /* j */
    uint64_t gm_l93; /* k */
    gm_b16_8 gm_l94; /* src */
    uint64_t gm_l95; /* r */
    uint64_t gm_l96; /* <tmp> */
    uint64_t gm_l97; /* <tmp> */
    uint64_t gm_l98; /* i */
    uint64_t gm_l99; /* k */
    GM_STACK_CHECK(&F, 8584u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    gm_tcfa6l7reoosn gm_l100;
    gm_tcfa6l7reoosn gm_l101;
    gm_tlehlk3mrhb8h gm_l102;
    gm_t1ec8br9ddkav gm_l103;
    gm_t1ec8br9ddkav gm_l104;
    gm_t1ec8br9ddkav gm_l105;
    gm_t1ec8br9ddkav gm_l106;
    gm_t1ec8br9ddkav gm_l107;
    gm_t1ec8br9ddkav gm_l108;
    uint8_t gm_l109;
    gm_tcfa6l7reoosn gm_l110;
    gm_tlehlk3mrhb8h gm_l111;
    gm_tcfa6l7reoosn gm_l112;
    gm_tcfa6l7reoosn gm_l113;
    uint8_t gm_l114;
    uint8_t gm_l115;
    gm_tf5srh4mp4b3i gm_l116;
    gm_tcfa6l7reoosn gm_l117;
    gm_tlehlk3mrhb8h gm_l118;
    gm_tcfa6l7reoosn gm_l119;
    gm_tlehlk3mrhb8h gm_l120;
    gm_tcfa6l7reoosn gm_l121;
    gm_tcfa6l7reoosn gm_l122;
    gm_tlehlk3mrhb8h gm_l123;
    gm_tcfa6l7reoosn gm_l124;
    gm_tlehlk3mrhb8h gm_l125;
    uint8_t gm_l126;
    gm_tlehlk3mrhb8h gm_l127;
    gm_tcfa6l7reoosn gm_l128;
    gm_tcfa6l7reoosn gm_l129;
    gm_tlehlk3mrhb8h gm_l130;
    gm_tcfa6l7reoosn gm_l131;
    gm_tlehlk3mrhb8h gm_l132;
    gm_tcfa6l7reoosn gm_l133;
    gm_tcfa6l7reoosn gm_l134;
    gm_tcfa6l7reoosn gm_l135;
    gm_tlehlk3mrhb8h gm_l136;
    uint8_t gm_l137;
    {
        {
            {
                {
                    {
                        {
                            uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t132 = (uint8_t)(t131 == ((uint8_t)41ULL));
                            if (!t132) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t134 = (uint8_t)(t133 == ((uint8_t)42ULL));
                            if (!t134) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t136 = (uint8_t)(t135 == ((uint8_t)43ULL));
                            if (!t136) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        {
                            uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t138 = (uint8_t)(t137 == ((uint8_t)44ULL));
                            if (!t138) {
                                goto gm_lb7;
                            }
                            goto gm_lb3;
                        }
gm_lb7:;
                        {
                            uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t140 = (uint8_t)(t139 == ((uint8_t)45ULL));
                            if (!t140) {
                                goto gm_lb8;
                            }
                            goto gm_lb3;
                        }
gm_lb8:;
                        {
                            uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t142 = (uint8_t)(t141 == ((uint8_t)46ULL));
                            if (!t142) {
                                goto gm_lb9;
                            }
                            goto gm_lb3;
                        }
gm_lb9:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    {
                        {
                            {
                                void * t143 = gm_l0;
                                gm_t88rcucg1b7uk t144 = gm_l4;
                                gm_f_kind_htv6093((void *)&gm_l102, t143, GM_CONV(gm_csguankko4lmhd, t144));
                            }
                            uint8_t t145 = GM_LD(uint8_t, (((uint8_t *)&gm_l102) + 0));
                            uint8_t t146 = (uint8_t)(t145 == ((uint8_t)11ULL));
                            if (!t146) {
                                goto gm_lb11;
                            }
                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l102) + 8));
                            gm_l8 = t147;
                            gm_t88rcucg1b7uk t148 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l102) + 8) + 8));
                            gm_l9 = t148;
                            void * t149 = gm_l0;
                            gm_t88rcucg1b7uk t150 = gm_l9;
                            uint64_t t151 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t149, t150);
                            if (gm_unw.kind) {
                                goto gm_ll130;
                            }
                            uint64_t t152 = gm_f_us_cuv01fp(t151);
                            gm_l10 = t152;
                            gm_l12 = ((uint64_t)0ULL);
                            uint64_t t153 = gm_l8;
                            uint64_t t154 = gm_f_us_cuv01fp(t153);
                            gm_l11 = t154;
                            {
                                for (;;) {
                                    uint64_t t155 = gm_l12;
                                    uint64_t t156 = gm_l11;
                                    uint8_t t157 = (t155 < t156);
                                    if (!t157) {
                                        goto gm_lb12;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t158 = gm_l12;
                                                gm_l13 = t158;
                                                void * t159 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t160)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t160, gm_srcns60k96jj1mt, 11, 18);
                                                void * t161 = GM_LD(void *, (((uint8_t *)t159) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                uint64_t t162 = GM_LD(uint64_t, ((((uint8_t *)t159) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                                uint64_t t163 = gm_l13;
                                                uint64_t t164 = gm_l10;
                                                uint64_t r165; bool o166 = __builtin_mul_overflow(t163, t164, &r165);
                                                if (o166) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 11, 23);
                                                uint64_t t167 = r165;
                                                uint64_t t168 = gm_l13;
                                                uint64_t r169; bool o170 = __builtin_add_overflow(t168, ((uint64_t)1ULL), &r169);
                                                if (o170) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 11, 32);
                                                uint64_t t171 = r169;
                                                uint64_t t172 = gm_l10;
                                                uint64_t r173; bool o174 = __builtin_mul_overflow(t171, t172, &r173);
                                                if (o174) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 11, 31);
                                                uint64_t t175 = r173;
                                                uint64_t t176 = (uintptr_t)t167;
                                                uint64_t t177 = (uintptr_t)t175;
                                                if (t176 > t177 || t177 > (uintptr_t)t162) gm_trap_slice(t176, t177, t162, gm_srcns60k96jj1mt, 11, 18);
                                                uint64_t t178 = ((uintptr_t)t175) - (uintptr_t)t167;
                                                gm_b16_8 t179;
                                                GM_ST(void *, (uint8_t *)&t179, (void *)(((uint8_t *)t161 + (uintptr_t)t167 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t179 + 8, (uintptr_t)(t178));
                                                gm_l14 = t179;
                                                void * t180 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t181)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t181, gm_srcns60k96jj1mt, 12, 18);
                                                void * t182 = GM_LD(void *, (((uint8_t *)t180) + (uintptr_t)((uint64_t)1ULL) * 16));
                                                uint64_t t183 = GM_LD(uint64_t, ((((uint8_t *)t180) + (uintptr_t)((uint64_t)1ULL) * 16) + 8));
                                                uint64_t t184 = gm_l13;
                                                uint64_t t185 = gm_l10;
                                                uint64_t r186; bool o187 = __builtin_mul_overflow(t184, t185, &r186);
                                                if (o187) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 12, 23);
                                                uint64_t t188 = r186;
                                                uint64_t t189 = gm_l13;
                                                uint64_t r190; bool o191 = __builtin_add_overflow(t189, ((uint64_t)1ULL), &r190);
                                                if (o191) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 12, 32);
                                                uint64_t t192 = r190;
                                                uint64_t t193 = gm_l10;
                                                uint64_t r194; bool o195 = __builtin_mul_overflow(t192, t193, &r194);
                                                if (o195) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 12, 31);
                                                uint64_t t196 = r194;
                                                uint64_t t197 = (uintptr_t)t188;
                                                uint64_t t198 = (uintptr_t)t196;
                                                if (t197 > t198 || t198 > (uintptr_t)t183) gm_trap_slice(t197, t198, t183, gm_srcns60k96jj1mt, 12, 18);
                                                uint64_t t199 = ((uintptr_t)t196) - (uintptr_t)t188;
                                                gm_b16_8 t200;
                                                GM_ST(void *, (uint8_t *)&t200, (void *)(((uint8_t *)t182 + (uintptr_t)t188 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t200 + 8, (uintptr_t)(t199));
                                                gm_l15 = t200;
                                                {
                                                    {
                                                        uint8_t t201 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                        uint8_t t202 = (uint8_t)(t201 == ((uint8_t)41ULL));
                                                        if (!t202) {
                                                            goto gm_lb18;
                                                        }
                                                        void * t203 = gm_l0;
                                                        gm_tl874t2atnlh3 t204 = gm_l1;
                                                        gm_t88rcucg1b7uk t205 = gm_l9;
                                                        gm_b16_8 t206 = gm_l14;
                                                        gm_b16_8 t207 = gm_l15;
                                                        gm_f_equal_e5vf82h((void *)&gm_l103, (void *)NULL, cx, NULL, t203, t204, t205, t206, t207);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll130;
                                                        }
                                                        uint8_t t208 = (uint8_t)!((((uint8_t *)&gm_l103))[0] != 0);
                                                        if (t208) {
                                                        } else {
                                                            gm_t76123gfet73g t209 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l103) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t209);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l103) + 8));
                                                        gm_l16 = t210;
                                                        goto gm_lb17;
                                                    }
gm_lb18:;
                                                    {
                                                        uint8_t t211 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                        uint8_t t212 = (uint8_t)(t211 == ((uint8_t)42ULL));
                                                        if (!t212) {
                                                            goto gm_lb19;
                                                        }
                                                        void * t213 = gm_l0;
                                                        gm_tl874t2atnlh3 t214 = gm_l1;
                                                        gm_t88rcucg1b7uk t215 = gm_l9;
                                                        gm_b16_8 t216 = gm_l14;
                                                        gm_b16_8 t217 = gm_l15;
                                                        gm_f_equal_e5vf82h((void *)&gm_l104, (void *)NULL, cx, NULL, t213, t214, t215, t216, t217);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll130;
                                                        }
                                                        uint8_t t218 = (uint8_t)!((((uint8_t *)&gm_l104))[0] != 0);
                                                        if (t218) {
                                                        } else {
                                                            gm_t76123gfet73g t219 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l104) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t219);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t220 = GM_LD(uint8_t, (((uint8_t *)&gm_l104) + 8));
                                                        uint8_t t221 = (uint8_t)!t220;
                                                        gm_l16 = t221;
                                                        goto gm_lb17;
                                                    }
gm_lb19:;
                                                    {
                                                        uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                        uint8_t t223 = (uint8_t)(t222 == ((uint8_t)43ULL));
                                                        if (!t223) {
                                                            goto gm_lb20;
                                                        }
                                                        void * t224 = gm_l0;
                                                        gm_tl874t2atnlh3 t225 = gm_l1;
                                                        gm_t88rcucg1b7uk t226 = gm_l9;
                                                        gm_b16_8 t227 = gm_l14;
                                                        gm_b16_8 t228 = gm_l15;
                                                        gm_ts6oqppjh0ba3 t229;
                                                        GM_ST(uint8_t, (uint8_t *)&t229 + 1, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t229 + 0), ((uint8_t)10ULL));
                                                        gm_f_cmp_op_mflafbf((void *)&gm_l105, (void *)NULL, cx, NULL, t224, t225, t229, t226, t227, t228);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll130;
                                                        }
                                                        uint8_t t230 = (uint8_t)!((((uint8_t *)&gm_l105))[0] != 0);
                                                        if (t230) {
                                                        } else {
                                                            gm_t76123gfet73g t231 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l105) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t231);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)&gm_l105) + 8));
                                                        gm_l16 = t232;
                                                        goto gm_lb17;
                                                    }
gm_lb20:;
                                                    {
                                                        uint8_t t233 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                        uint8_t t234 = (uint8_t)(t233 == ((uint8_t)44ULL));
                                                        if (!t234) {
                                                            goto gm_lb21;
                                                        }
                                                        void * t235 = gm_l0;
                                                        gm_tl874t2atnlh3 t236 = gm_l1;
                                                        gm_t88rcucg1b7uk t237 = gm_l9;
                                                        gm_b16_8 t238 = gm_l14;
                                                        gm_b16_8 t239 = gm_l15;
                                                        gm_ts6oqppjh0ba3 t240;
                                                        GM_ST(uint8_t, (uint8_t *)&t240 + 1, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t240 + 0), ((uint8_t)11ULL));
                                                        gm_f_cmp_op_mflafbf((void *)&gm_l106, (void *)NULL, cx, NULL, t235, t236, t240, t237, t238, t239);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll130;
                                                        }
                                                        uint8_t t241 = (uint8_t)!((((uint8_t *)&gm_l106))[0] != 0);
                                                        if (t241) {
                                                        } else {
                                                            gm_t76123gfet73g t242 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l106) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t242);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t243 = GM_LD(uint8_t, (((uint8_t *)&gm_l106) + 8));
                                                        gm_l16 = t243;
                                                        goto gm_lb17;
                                                    }
gm_lb21:;
                                                    {
                                                        uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                        uint8_t t245 = (uint8_t)(t244 == ((uint8_t)45ULL));
                                                        if (!t245) {
                                                            goto gm_lb22;
                                                        }
                                                        void * t246 = gm_l0;
                                                        gm_tl874t2atnlh3 t247 = gm_l1;
                                                        gm_t88rcucg1b7uk t248 = gm_l9;
                                                        gm_b16_8 t249 = gm_l14;
                                                        gm_b16_8 t250 = gm_l15;
                                                        gm_ts6oqppjh0ba3 t251;
                                                        GM_ST(uint8_t, (uint8_t *)&t251 + 1, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t251 + 0), ((uint8_t)12ULL));
                                                        gm_f_cmp_op_mflafbf((void *)&gm_l107, (void *)NULL, cx, NULL, t246, t247, t251, t248, t249, t250);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll130;
                                                        }
                                                        uint8_t t252 = (uint8_t)!((((uint8_t *)&gm_l107))[0] != 0);
                                                        if (t252) {
                                                        } else {
                                                            gm_t76123gfet73g t253 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l107) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t253);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t254 = GM_LD(uint8_t, (((uint8_t *)&gm_l107) + 8));
                                                        gm_l16 = t254;
                                                        goto gm_lb17;
                                                    }
gm_lb22:;
                                                    {
                                                        void * t255 = gm_l0;
                                                        gm_tl874t2atnlh3 t256 = gm_l1;
                                                        gm_t88rcucg1b7uk t257 = gm_l9;
                                                        gm_b16_8 t258 = gm_l14;
                                                        gm_b16_8 t259 = gm_l15;
                                                        gm_ts6oqppjh0ba3 t260;
                                                        GM_ST(uint8_t, (uint8_t *)&t260 + 1, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t260 + 0), ((uint8_t)13ULL));
                                                        gm_f_cmp_op_mflafbf((void *)&gm_l108, (void *)NULL, cx, NULL, t255, t256, t260, t257, t258, t259);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll130;
                                                        }
                                                        uint8_t t261 = (uint8_t)!((((uint8_t *)&gm_l108))[0] != 0);
                                                        if (t261) {
                                                        } else {
                                                            gm_t76123gfet73g t262 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l108) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t262);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t263 = GM_LD(uint8_t, (((uint8_t *)&gm_l108) + 8));
                                                        gm_l16 = t263;
                                                        goto gm_lb17;
                                                    }
gm_lb23:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 13, 18);
                                                }
gm_lb17:;
                                                void * t264 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                uint64_t t266 = gm_l13;
                                                if ((uintptr_t)t266 >= (uintptr_t)(t265)) gm_trap_index((uintptr_t)t266, t265, gm_srcns60k96jj1mt, 21, 13);
                                                uint8_t t267 = gm_l16;
                                                if (t267) {
                                                    gm_l109 = ((uint8_t)1ULL);
                                                } else {
                                                    gm_l109 = ((uint8_t)0ULL);
                                                }
                                                uint8_t t268 = gm_l109;
                                                GM_ST(uint8_t, (((uint8_t *)t264) + (uintptr_t)t266 * 1), t268);
                                                goto gm_lb15;
                                            }
gm_lb16:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 10, 9);
                                        }
gm_lb15:;
                                    }
gm_lb14:;
                                    uint64_t t269 = gm_l12;
                                    uint64_t t270 = (uint64_t)((uint64_t)t269 + (uint64_t)((uint64_t)1ULL));
                                    gm_l12 = t270;
                                }
                            }
gm_lb12:;
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l101 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l101 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l101 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l101 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l101 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l101 + 24, 0);
                                ((uint8_t *)&gm_l101)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l101 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb10;
                        }
gm_lb11:;
                        {
                            void * t271 = gm_l0;
                            gm_tl874t2atnlh3 t272 = gm_l1;
                            gm_b16_8 t273;
                            GM_ST(void *, (uint8_t *)&t273, (void *)(gm_s4lpfn3di4rp9));
                            GM_ST(uintptr_t, (uint8_t *)&t273 + 8, (uintptr_t)(65));
                            gm_t76123gfet73g t274;
                            gm_f_trap_qh84l9d((void *)&t274, (void *)NULL, cx, NULL, t271, t272, t273);
                            if (gm_unw.kind) {
                                goto gm_ll130;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t274);
                            goto gm_fdone;
                        }
                        gm_l101 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
gm_lb10:;
                    memmove(((uint8_t *)&gm_l100), ((uint8_t *)&gm_l101), 32);
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    {
                        {
                            uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t277 = (uint8_t)(t276 == ((uint8_t)47ULL));
                            if (!t277) {
                                goto gm_lb26;
                            }
                            goto gm_lb25;
                        }
gm_lb26:;
                        {
                            uint8_t t278 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t279 = (uint8_t)(t278 == ((uint8_t)48ULL));
                            if (!t279) {
                                goto gm_lb27;
                            }
                            goto gm_lb25;
                        }
gm_lb27:;
                        {
                            uint8_t t280 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t281 = (uint8_t)(t280 == ((uint8_t)49ULL));
                            if (!t281) {
                                goto gm_lb28;
                            }
                            goto gm_lb25;
                        }
gm_lb28:;
                        goto gm_lb24;
                    }
gm_lb25:;
                    {
                        {
                            {
                                void * t284 = gm_l0;
                                gm_t88rcucg1b7uk t285 = gm_l4;
                                gm_f_kind_htv6093((void *)&gm_l111, t284, GM_CONV(gm_csguankko4lmhd, t285));
                            }
                            uint8_t t286 = GM_LD(uint8_t, (((uint8_t *)&gm_l111) + 0));
                            uint8_t t287 = (uint8_t)(t286 == ((uint8_t)11ULL));
                            if (!t287) {
                                goto gm_lb30;
                            }
                            uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)&gm_l111) + 8));
                            gm_l17 = t288;
                            gm_t88rcucg1b7uk t289 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l111) + 8) + 8));
                            gm_l18 = t289;
                            {
                                void * t291 = gm_l0;
                                gm_t88rcucg1b7uk t292 = gm_l18;
                                uint64_t t293 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t291, t292);
                                if (gm_unw.kind) {
                                    goto gm_ll283;
                                }
                                uint64_t t294 = gm_f_us_cuv01fp(t293);
                                gm_l19 = t294;
                                void * t295 = gm_l0;
                                gm_t2lqu8jsj511d t296 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_kpppm1j(t295));
                                gm_l20 = t296;
                                void * t297 = gm_l0;
                                uint64_t t298 = gm_l19;
                                uint64_t t299 = (uint64_t)t298;
                                gm_b16_8 t300 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t297, t299);
                                if (gm_unw.kind) {
                                    goto gm_ll283;
                                }
                                gm_l21 = t300;
                                gm_b16_8 t301 = gm_l21;
                                void * t302 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t303)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t303, gm_srcns60k96jj1mt, 29, 23);
                                void * t304 = GM_LD(void *, (((uint8_t *)t302) + (uintptr_t)((uint64_t)0ULL) * 16));
                                uint64_t t305 = GM_LD(uint64_t, ((((uint8_t *)t302) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                uint64_t t306 = gm_l19;
                                uint64_t t307 = (uintptr_t)((uint64_t)0ULL);
                                uint64_t t308 = (uintptr_t)t306;
                                if (t307 > t308 || t308 > (uintptr_t)t305) gm_trap_slice(t307, t308, t305, gm_srcns60k96jj1mt, 29, 23);
                                uint64_t t309 = ((uintptr_t)t306) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t310;
                                GM_ST(void *, (uint8_t *)&t310, (void *)(((uint8_t *)t304 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t310 + 8, (uintptr_t)(t309));
                                gm_b16_8 t311 = GM_LD(gm_b16_8, ((uint8_t *)&t310));
                                gm_f_copy_from_f7j6p05(t301, t311);
                                void * t312 = gm_l0;
                                uint64_t t313 = gm_l19;
                                uint64_t t314 = (uint64_t)t313;
                                gm_b16_8 t315 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t312, t314);
                                if (gm_unw.kind) {
                                    goto gm_ll283;
                                }
                                gm_l22 = t315;
                                gm_trqfvmjtt4sij t316;
                                gm_f_list_fufbgf7((void *)&t316, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll283;
                                }
                                F.l23 = t316;
                                gm_l25 = ((uint64_t)1ULL);
                                uint64_t t317 = gm_l17;
                                uint64_t t318 = gm_f_us_cuv01fp(t317);
                                gm_l24 = t318;
                                {
                                    for (;;) {
                                        uint64_t t319 = gm_l25;
                                        uint64_t t320 = gm_l24;
                                        uint8_t t321 = (t319 < t320);
                                        if (!t321) {
                                            goto gm_lb32;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t322 = gm_l25;
                                                    gm_l26 = t322;
                                                    void * t323 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                    uint64_t t324 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t324)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t324, gm_srcns60k96jj1mt, 34, 18);
                                                    void * t325 = GM_LD(void *, (((uint8_t *)t323) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                    uint64_t t326 = GM_LD(uint64_t, ((((uint8_t *)t323) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                                    uint64_t t327 = gm_l26;
                                                    uint64_t t328 = gm_l19;
                                                    uint64_t r329; bool o330 = __builtin_mul_overflow(t327, t328, &r329);
                                                    if (o330) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 34, 23);
                                                    uint64_t t331 = r329;
                                                    uint64_t t332 = gm_l26;
                                                    uint64_t r333; bool o334 = __builtin_add_overflow(t332, ((uint64_t)1ULL), &r333);
                                                    if (o334) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 34, 32);
                                                    uint64_t t335 = r333;
                                                    uint64_t t336 = gm_l19;
                                                    uint64_t r337; bool o338 = __builtin_mul_overflow(t335, t336, &r337);
                                                    if (o338) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 34, 31);
                                                    uint64_t t339 = r337;
                                                    uint64_t t340 = (uintptr_t)t331;
                                                    uint64_t t341 = (uintptr_t)t339;
                                                    if (t340 > t341 || t341 > (uintptr_t)t326) gm_trap_slice(t340, t341, t326, gm_srcns60k96jj1mt, 34, 18);
                                                    uint64_t t342 = ((uintptr_t)t339) - (uintptr_t)t331;
                                                    gm_b16_8 t343;
                                                    GM_ST(void *, (uint8_t *)&t343, (void *)(((uint8_t *)t325 + (uintptr_t)t331 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t343 + 8, (uintptr_t)(t342));
                                                    gm_l27 = t343;
                                                    gm_t15hmfia7l7vj t344 = gm_l2;
                                                    uint8_t t345 = GM_LD(uint8_t, (((uint8_t *)&t344) + 0));
                                                    uint8_t t346 = (uint8_t)((t345 == ((uint8_t)47ULL)));
                                                    gm_t15hmfia7l7vj t347;
                                                    GM_ST(uint8_t, (uint8_t *)&t347 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t347 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t347 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t347 + 8, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t347 + 0), ((uint8_t)47ULL));
                                                    if (t346) {
                                                        void * t348 = gm_l0;
                                                        gm_tl874t2atnlh3 t349 = gm_l1;
                                                        gm_t9qkh0rsooc8d t350;
                                                        GM_ST(uint8_t, ((uint8_t *)&t350 + 0), ((uint8_t)0ULL));
                                                        gm_t88rcucg1b7uk t351 = gm_l18;
                                                        gm_t88rcucg1b7uk t352 = gm_l18;
                                                        gm_t88rcucg1b7uk t353 = gm_l18;
                                                        gm_b16_8 t354 = gm_l21;
                                                        gm_b16_8 t355 = gm_l27;
                                                        gm_b16_8 t356 = gm_l22;
                                                        gm_ts6oqppjh0ba3 t357;
                                                        GM_ST(uint8_t, ((uint8_t *)&t357 + 0), ((uint8_t)0ULL));
                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t357 + 1), t350);
                                                        gm_f_binop_nrsq3mp((void *)&gm_l112, (void *)NULL, cx, NULL, t348, t349, t357, t351, t352, t353, t354, t355, t356);
                                                        if (gm_unw.kind) {
                                                            goto gm_ld290_1;
                                                        }
                                                        uint8_t t358 = (uint8_t)!((((uint8_t *)&gm_l112))[0] != 0);
                                                        if (t358) {
                                                        } else {
                                                            gm_t76123gfet73g t359 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l112) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                                            ((uint8_t *)&F.ret)[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t359);
                                                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                                            goto gm_ld290_1;
                                                        }
                                                    } else {
                                                        void * t360 = (void *)((uint8_t *)&F.l23);
                                                        gm_f_truncate_j7f0pmi(t360, ((uint64_t)0ULL));
                                                        void * t361 = (void *)((uint8_t *)&F.l23);
                                                        gm_b16_8 t362 = gm_l21;
                                                        gm_b0_1 t363 = gm_f_push_rluch9r((void *)NULL, cx, NULL, t361, t362);
                                                        if (gm_unw.kind) {
                                                            goto gm_ld290_1;
                                                        }
                                                        void * t364 = (void *)((uint8_t *)&F.l23);
                                                        gm_b16_8 t365 = gm_l27;
                                                        gm_b0_1 t366 = gm_f_push_rluch9r((void *)NULL, cx, NULL, t364, t365);
                                                        if (gm_unw.kind) {
                                                            goto gm_ld290_1;
                                                        }
                                                        gm_t15hmfia7l7vj t367 = gm_l2;
                                                        uint8_t t368 = GM_LD(uint8_t, (((uint8_t *)&t367) + 0));
                                                        uint8_t t369 = (uint8_t)((t368 == ((uint8_t)48ULL)));
                                                        gm_t15hmfia7l7vj t370;
                                                        GM_ST(uint8_t, (uint8_t *)&t370 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t370 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t370 + 4, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t370 + 8, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t370 + 0), ((uint8_t)48ULL));
                                                        if (t369) {
                                                            gm_t15hmfia7l7vj t371;
                                                            GM_ST(uint8_t, (uint8_t *)&t371 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t371 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t371 + 4, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t371 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t371 + 0), ((uint8_t)17ULL));
                                                            gm_l28 = t371;
                                                        } else {
                                                            gm_t15hmfia7l7vj t372;
                                                            GM_ST(uint8_t, (uint8_t *)&t372 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t372 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t372 + 4, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t372 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t372 + 0), ((uint8_t)18ULL));
                                                            gm_l28 = t372;
                                                        }
                                                        void * t373 = gm_l0;
                                                        gm_tl874t2atnlh3 t374 = gm_l1;
                                                        gm_t15hmfia7l7vj t375 = gm_l28;
                                                        gm_t88rcucg1b7uk t376 = gm_l18;
                                                        gm_t88rcucg1b7uk t377 = gm_l18;
                                                        gm_t88rcucg1b7uk t378 = gm_l18;
                                                        gm_b16_8 t379 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
                                                        gm_b16_8 t380 = gm_l22;
                                                        gm_f_apply_builtin_41dffti((void *)&gm_l113, (void *)NULL, cx, NULL, t373, t374, t375, t376, t377, t378, t379, t380);
                                                        if (gm_unw.kind) {
                                                            goto gm_ld290_1;
                                                        }
                                                        uint8_t t381 = (uint8_t)!((((uint8_t *)&gm_l113))[0] != 0);
                                                        if (t381) {
                                                        } else {
                                                            gm_t76123gfet73g t382 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l113) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                                            ((uint8_t *)&F.ret)[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t382);
                                                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                                            goto gm_ld290_1;
                                                        }
                                                    }
                                                    gm_b16_8 t383 = gm_l21;
                                                    gm_b16_8 t384 = gm_l22;
                                                    gm_b16_8 t385 = GM_LD(gm_b16_8, ((uint8_t *)&t384));
                                                    gm_f_copy_from_f7j6p05(t383, t385);
                                                    goto gm_lb35;
                                                }
gm_lb36:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 33, 9);
                                            }
gm_lb35:;
                                        }
gm_lb34:;
                                        uint64_t t386 = gm_l25;
                                        uint64_t t387 = (uint64_t)((uint64_t)t386 + (uint64_t)((uint64_t)1ULL));
                                        gm_l25 = t387;
                                    }
                                }
gm_lb32:;
                                gm_b16_8 t388 = gm_l7;
                                gm_b16_8 t389 = gm_l21;
                                gm_b16_8 t390 = GM_LD(gm_b16_8, ((uint8_t *)&t389));
                                gm_f_copy_from_f7j6p05(t388, t390);
                                void * t391 = gm_l0;
                                gm_t2lqu8jsj511d t392 = gm_l20;
                                gm_f_release_jn5kqdi(t391, GM_CONV(gm_csc7lc6jlkqkuq, t392));
                            }
                            {
                                void * t394 = (void *)((uint8_t *)&F.l23);
                                gm_f_deinit_tq06jtm(t394);
                            }
                            goto gm_ls395;
gm_ld290_1:;
                            {
                                gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                                void * t397 = (void *)((uint8_t *)&F.l23);
                                gm_f_deinit_tq06jtm(t397);
                                gm_unw = gm_saved;
                            }
                            goto gm_ll283;
gm_ls395:;
gm_lb31:;
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l110 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l110 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l110 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l110 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l110 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l110 + 24, 0);
                                ((uint8_t *)&gm_l110)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l110 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb29;
                        }
                        goto gm_ls398;
gm_ll283:;
                        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741853) {
                        gm_unw.kind = GM_NONE; goto gm_lb30; }
                        goto gm_ll282;
gm_ls398:;
gm_lb30:;
                        {
                            void * t399 = gm_l0;
                            gm_tl874t2atnlh3 t400 = gm_l1;
                            gm_b16_8 t401;
                            GM_ST(void *, (uint8_t *)&t401, (void *)(gm_sm94b3smoinpd));
                            GM_ST(uintptr_t, (uint8_t *)&t401 + 8, (uintptr_t)(59));
                            gm_t76123gfet73g t402;
                            gm_f_trap_qh84l9d((void *)&t402, (void *)NULL, cx, NULL, t399, t400, t401);
                            if (gm_unw.kind) {
                                goto gm_ll282;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t402);
                            goto gm_fdone;
                        }
                        gm_l110 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
                    goto gm_ls403;
gm_ll282:;
                    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741852) {
                    gm_unw.kind = GM_NONE; goto gm_lb29; }
                    goto gm_ll275;
gm_ls403:;
gm_lb29:;
                    memmove(((uint8_t *)&gm_l100), ((uint8_t *)&gm_l110), 32);
                    goto gm_lb1;
                }
                goto gm_ls404;
gm_ll275:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741847) {
                gm_unw.kind = GM_NONE; goto gm_lb24; }
                goto gm_ll130;
gm_ls404:;
gm_lb24:;
            }
            {
                {
                    uint8_t t405 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t406 = (uint8_t)(t405 == ((uint8_t)50ULL));
                    if (!t406) {
                        goto gm_lb37;
                    }
                    gm_l29 = ((uint8_t)1);
                    void * t407 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t408 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t408)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t408, gm_srcns60k96jj1mt, 51, 18);
                    gm_b16_8 t409 = GM_LD(gm_b16_8, (((uint8_t *)t407) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_l30 = t409;
                    gm_l31 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t410 = gm_l31;
                            uint64_t t411 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint8_t t412 = (t410 < t411);
                            if (!t412) {
                                goto gm_lb38;
                            }
                            {
                                void * t413 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                uint64_t t414 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                uint64_t t415 = gm_l31;
                                {
                                    {
                                        uint8_t t416 = GM_LD(uint8_t, (((uint8_t *)t413) + (uintptr_t)t415 * 1));
                                        gm_l32 = t416;
                                        uint8_t t417 = gm_l32;
                                        uint8_t t418 = ((t417 == ((uint8_t)0ULL)));
                                        if (t418) {
                                            gm_l29 = ((uint8_t)0);
                                        }
                                        goto gm_lb41;
                                    }
gm_lb42:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 51, 9);
                                }
gm_lb41:;
                            }
gm_lb40:;
                            uint64_t t419 = gm_l31;
                            uint64_t t420 = (uint64_t)((uint64_t)t419 + (uint64_t)((uint64_t)1ULL));
                            gm_l31 = t420;
                        }
                    }
gm_lb38:;
                    void * t421 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t422 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t422)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t422, gm_srcns60k96jj1mt, 54, 9);
                    uint8_t t423 = gm_l29;
                    if (t423) {
                        gm_l114 = ((uint8_t)1ULL);
                    } else {
                        gm_l114 = ((uint8_t)0ULL);
                    }
                    uint8_t t424 = gm_l114;
                    GM_ST(uint8_t, (((uint8_t *)t421) + (uintptr_t)((uint64_t)0ULL) * 1), t424);
                    GM_ST(uint8_t, (uint8_t *)&gm_l100 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l100 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l100 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 24, 0);
                    ((uint8_t *)&gm_l100)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l100 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb37:;
                {
                    uint8_t t425 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t426 = (uint8_t)(t425 == ((uint8_t)51ULL));
                    if (!t426) {
                        goto gm_lb43;
                    }
                    gm_l33 = ((uint8_t)0);
                    void * t427 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t428 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t428)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t428, gm_srcns60k96jj1mt, 58, 18);
                    gm_b16_8 t429 = GM_LD(gm_b16_8, (((uint8_t *)t427) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_l34 = t429;
                    gm_l35 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t430 = gm_l35;
                            uint64_t t431 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                            uint8_t t432 = (t430 < t431);
                            if (!t432) {
                                goto gm_lb44;
                            }
                            {
                                void * t433 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                uint64_t t434 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                uint64_t t435 = gm_l35;
                                {
                                    {
                                        uint8_t t436 = GM_LD(uint8_t, (((uint8_t *)t433) + (uintptr_t)t435 * 1));
                                        gm_l36 = t436;
                                        uint8_t t437 = gm_l36;
                                        uint8_t t438 = (!(t437 == ((uint8_t)0ULL)));
                                        if (t438) {
                                            gm_l33 = ((uint8_t)1);
                                        }
                                        goto gm_lb47;
                                    }
gm_lb48:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 58, 9);
                                }
gm_lb47:;
                            }
gm_lb46:;
                            uint64_t t439 = gm_l35;
                            uint64_t t440 = (uint64_t)((uint64_t)t439 + (uint64_t)((uint64_t)1ULL));
                            gm_l35 = t440;
                        }
                    }
gm_lb44:;
                    void * t441 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t442 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t442)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t442, gm_srcns60k96jj1mt, 61, 9);
                    uint8_t t443 = gm_l33;
                    if (t443) {
                        gm_l115 = ((uint8_t)1ULL);
                    } else {
                        gm_l115 = ((uint8_t)0ULL);
                    }
                    uint8_t t444 = gm_l115;
                    GM_ST(uint8_t, (((uint8_t *)t441) + (uintptr_t)((uint64_t)0ULL) * 1), t444);
                    GM_ST(uint8_t, (uint8_t *)&gm_l100 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l100 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l100 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 24, 0);
                    ((uint8_t *)&gm_l100)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l100 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb43:;
            }
            {
                {
                    uint8_t t445 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t446 = (uint8_t)(t445 == ((uint8_t)53ULL));
                    if (!t446) {
                        goto gm_lb49;
                    }
                    gm_b16_8 t447 = gm_l7;
                    gm_f_fill_abmf5g5(t447, ((uint8_t)0ULL));
                    void * t448 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t449 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t449)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t449, gm_srcns60k96jj1mt, 65, 31);
                    gm_b16_8 t450 = GM_LD(gm_b16_8, (((uint8_t *)t448) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t451 = GM_LD(gm_b16_8, ((uint8_t *)&t450));
                    gm_l37 = t451;
                    gm_l38 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t452 = gm_l38;
                            uint64_t t453 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                            uint8_t t454 = (t452 < t453);
                            if (!t454) {
                                goto gm_lb50;
                            }
                            {
                                uint64_t t455 = gm_l38;
                                void * t456 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                uint64_t t457 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                uint64_t t458 = gm_l38;
                                uint8_t t459 = GM_LD(uint8_t, (((uint8_t *)t456) + (uintptr_t)t458 * 1));
                                gm_tf5srh4mp4b3i t460;
                                GM_ST(uint8_t, (uint8_t *)&t460 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t460 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t460 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t460 + 0), t455);
                                GM_ST(uint8_t, ((uint8_t *)&t460 + 8), t459);
                                gm_l116 = t460;
                                {
                                    {
                                        uint64_t t461 = GM_LD(uint64_t, ((uint8_t *)&gm_l116));
                                        gm_l39 = t461;
                                        uint8_t t462 = GM_LD(uint8_t, (((uint8_t *)&gm_l116) + 8));
                                        gm_l40 = t462;
                                        uint8_t t463 = gm_l40;
                                        uint8_t t464 = (!(t463 == ((uint8_t)0ULL)));
                                        if (t464) {
                                            memset(((uint8_t *)&gm_l41), 0, 8);
                                            void * t465 = gm_l0;
                                            void * t466 = (void *)((uint8_t *)&gm_l41);
                                            void * t467 = gm_l0;
                                            void * t468 = gm_l0;
                                            gm_t88rcucg1b7uk t469 = gm_l3;
                                            gm_t88rcucg1b7uk t470 = GM_CONV(gm_t88rcucg1b7uk, gm_f_opt_inner_q4ga84u(t468, GM_CONV(gm_csguankko4lmhd, t469)));
                                            uint64_t t471 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t467, t470);
                                            if (gm_unw.kind) {
                                                goto gm_ll130;
                                            }
                                            uint64_t t472 = gm_f_us_cuv01fp(t471);
                                            uint64_t t473 = (uintptr_t)((uint64_t)0ULL);
                                            uint64_t t474 = (uintptr_t)t472;
                                            if (t473 > t474 || t474 > (uintptr_t)((uint64_t)8ULL)) gm_trap_slice(t473, t474, ((uint64_t)8ULL), gm_srcns60k96jj1mt, 68, 28);
                                            uint64_t t475 = ((uintptr_t)t472) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t476;
                                            GM_ST(void *, (uint8_t *)&t476, (void *)(((uint8_t *)t466 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                            GM_ST(uintptr_t, (uint8_t *)&t476 + 8, (uintptr_t)(t475));
                                            uint64_t t477 = gm_l39;
                                            unsigned __int128 t478 = (unsigned __int128)t477;
                                            gm_f_put_uint_cddin99(t465, t476, t478);
                                            void * t479 = gm_l0;
                                            gm_t88rcucg1b7uk t480 = gm_l3;
                                            gm_b16_8 t481 = gm_l7;
                                            void * t482 = (void *)((uint8_t *)&gm_l41);
                                            void * t483 = gm_l0;
                                            void * t484 = gm_l0;
                                            gm_t88rcucg1b7uk t485 = gm_l3;
                                            gm_t88rcucg1b7uk t486 = GM_CONV(gm_t88rcucg1b7uk, gm_f_opt_inner_q4ga84u(t484, GM_CONV(gm_csguankko4lmhd, t485)));
                                            uint64_t t487 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t483, t486);
                                            if (gm_unw.kind) {
                                                goto gm_ll130;
                                            }
                                            uint64_t t488 = gm_f_us_cuv01fp(t487);
                                            uint64_t t489 = (uintptr_t)((uint64_t)0ULL);
                                            uint64_t t490 = (uintptr_t)t488;
                                            if (t489 > t490 || t490 > (uintptr_t)((uint64_t)8ULL)) gm_trap_slice(t489, t490, ((uint64_t)8ULL), gm_srcns60k96jj1mt, 69, 42);
                                            uint64_t t491 = ((uintptr_t)t488) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t492;
                                            GM_ST(void *, (uint8_t *)&t492, (void *)(((uint8_t *)t482 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                            GM_ST(uintptr_t, (uint8_t *)&t492 + 8, (uintptr_t)(t491));
                                            gm_b16_8 t493 = GM_LD(gm_b16_8, ((uint8_t *)&t492));
                                            gm_b0_1 t494 = gm_f_make_some_tvb9ubk((void *)NULL, cx, NULL, t479, t480, t481, t493);
                                            if (gm_unw.kind) {
                                                goto gm_ll130;
                                            }
                                            goto gm_lb50;
                                        }
                                        goto gm_lb53;
                                    }
gm_lb54:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 65, 9);
                                }
gm_lb53:;
                            }
gm_lb52:;
                            uint64_t t495 = gm_l38;
                            uint64_t t496 = (uint64_t)((uint64_t)t495 + (uint64_t)((uint64_t)1ULL));
                            gm_l38 = t496;
                        }
                    }
gm_lb50:;
                    GM_ST(uint8_t, (uint8_t *)&gm_l100 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l100 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l100 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 24, 0);
                    ((uint8_t *)&gm_l100)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l100 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb49:;
            }
            {
                {
                    uint8_t t497 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t498 = (uint8_t)(t497 == ((uint8_t)52ULL));
                    if (!t498) {
                        goto gm_lb55;
                    }
                    gm_l42 = ((uint64_t)0ULL);
                    void * t499 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t500 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t500)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t500, gm_srcns60k96jj1mt, 76, 18);
                    gm_b16_8 t501 = GM_LD(gm_b16_8, (((uint8_t *)t499) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_l43 = t501;
                    gm_l44 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t502 = gm_l44;
                            uint64_t t503 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                            uint8_t t504 = (t502 < t503);
                            if (!t504) {
                                goto gm_lb56;
                            }
                            {
                                void * t505 = GM_LD(void *, ((uint8_t *)&gm_l43));
                                uint64_t t506 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                uint64_t t507 = gm_l44;
                                {
                                    {
                                        uint8_t t508 = GM_LD(uint8_t, (((uint8_t *)t505) + (uintptr_t)t507 * 1));
                                        gm_l45 = t508;
                                        uint8_t t509 = gm_l45;
                                        uint8_t t510 = (!(t509 == ((uint8_t)0ULL)));
                                        if (t510) {
                                            uint64_t t511 = gm_l42;
                                            uint64_t r512; bool o513 = __builtin_add_overflow(t511, ((uint64_t)1ULL), &r512);
                                            if (o513) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 77, 29);
                                            uint64_t t514 = r512;
                                            gm_l42 = t514;
                                        }
                                        goto gm_lb59;
                                    }
gm_lb60:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 76, 9);
                                }
gm_lb59:;
                            }
gm_lb58:;
                            uint64_t t515 = gm_l44;
                            uint64_t t516 = (uint64_t)((uint64_t)t515 + (uint64_t)((uint64_t)1ULL));
                            gm_l44 = t516;
                        }
                    }
gm_lb56:;
                    void * t517 = gm_l0;
                    gm_b16_8 t518 = gm_l7;
                    uint64_t t519 = gm_l42;
                    unsigned __int128 t520 = (unsigned __int128)t519;
                    gm_f_put_uint_cddin99(t517, t518, t520);
                    GM_ST(uint8_t, (uint8_t *)&gm_l100 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l100 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l100 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 24, 0);
                    ((uint8_t *)&gm_l100)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l100 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb55:;
                {
                    uint8_t t521 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t522 = (uint8_t)(t521 == ((uint8_t)54ULL));
                    if (!t522) {
                        goto gm_lb61;
                    }
                    {
                        {
                            {
                                void * t523 = gm_l0;
                                gm_t88rcucg1b7uk t524 = gm_l5;
                                gm_f_kind_htv6093((void *)&gm_l118, t523, GM_CONV(gm_csguankko4lmhd, t524));
                            }
                            uint8_t t525 = GM_LD(uint8_t, (((uint8_t *)&gm_l118) + 0));
                            uint8_t t526 = (uint8_t)(t525 == ((uint8_t)11ULL));
                            if (!t526) {
                                goto gm_lb63;
                            }
                            uint64_t t527 = GM_LD(uint64_t, (((uint8_t *)&gm_l118) + 8));
                            gm_l46 = t527;
                            gm_t88rcucg1b7uk t528 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l118) + 8) + 8));
                            gm_l47 = t528;
                            void * t529 = gm_l0;
                            gm_t88rcucg1b7uk t530 = gm_l47;
                            uint64_t t531 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t529, t530);
                            if (gm_unw.kind) {
                                goto gm_ll130;
                            }
                            uint64_t t532 = gm_f_us_cuv01fp(t531);
                            gm_l48 = t532;
                            gm_b16_8 t533 = gm_l7;
                            void * t534 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t535 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t535)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t535, gm_srcns60k96jj1mt, 84, 23);
                            gm_b16_8 t536 = GM_LD(gm_b16_8, (((uint8_t *)t534) + (uintptr_t)((uint64_t)2ULL) * 16));
                            gm_b16_8 t537 = GM_LD(gm_b16_8, ((uint8_t *)&t536));
                            gm_f_copy_from_f7j6p05(t533, t537);
                            gm_l50 = ((uint64_t)0ULL);
                            uint64_t t538 = gm_l46;
                            uint64_t t539 = gm_f_us_cuv01fp(t538);
                            gm_l49 = t539;
                            {
                                for (;;) {
                                    uint64_t t540 = gm_l50;
                                    uint64_t t541 = gm_l49;
                                    uint8_t t542 = (t540 < t541);
                                    if (!t542) {
                                        goto gm_lb64;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t543 = gm_l50;
                                                gm_l51 = t543;
                                                void * t544 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                uint64_t t545 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t545)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t545, gm_srcns60k96jj1mt, 86, 16);
                                                void * t546 = GM_LD(void *, (((uint8_t *)t544) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                uint64_t t547 = GM_LD(uint64_t, ((((uint8_t *)t544) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                                uint64_t t548 = gm_l51;
                                                if ((uintptr_t)t548 >= (uintptr_t)(t547)) gm_trap_index((uintptr_t)t548, t547, gm_srcns60k96jj1mt, 86, 16);
                                                uint8_t t549 = GM_LD(uint8_t, (((uint8_t *)t546) + (uintptr_t)t548 * 1));
                                                uint8_t t550 = (!(t549 == ((uint8_t)0ULL)));
                                                if (t550) {
                                                    void * t551 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t552 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t553 = gm_l51;
                                                    uint64_t t554 = gm_l48;
                                                    uint64_t r555; bool o556 = __builtin_mul_overflow(t553, t554, &r555);
                                                    if (o556) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 86, 39);
                                                    uint64_t t557 = r555;
                                                    uint64_t t558 = gm_l51;
                                                    uint64_t r559; bool o560 = __builtin_add_overflow(t558, ((uint64_t)1ULL), &r559);
                                                    if (o560) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 86, 48);
                                                    uint64_t t561 = r559;
                                                    uint64_t t562 = gm_l48;
                                                    uint64_t r563; bool o564 = __builtin_mul_overflow(t561, t562, &r563);
                                                    if (o564) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 86, 47);
                                                    uint64_t t565 = r563;
                                                    uint64_t t566 = (uintptr_t)t557;
                                                    uint64_t t567 = (uintptr_t)t565;
                                                    if (t566 > t567 || t567 > (uintptr_t)t552) gm_trap_slice(t566, t567, t552, gm_srcns60k96jj1mt, 86, 35);
                                                    uint64_t t568 = ((uintptr_t)t565) - (uintptr_t)t557;
                                                    gm_b16_8 t569;
                                                    GM_ST(void *, (uint8_t *)&t569, (void *)(((uint8_t *)t551 + (uintptr_t)t557 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t569 + 8, (uintptr_t)(t568));
                                                    void * t570 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                    uint64_t t571 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t571)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t571, gm_srcns60k96jj1mt, 86, 71);
                                                    void * t572 = GM_LD(void *, (((uint8_t *)t570) + (uintptr_t)((uint64_t)1ULL) * 16));
                                                    uint64_t t573 = GM_LD(uint64_t, ((((uint8_t *)t570) + (uintptr_t)((uint64_t)1ULL) * 16) + 8));
                                                    uint64_t t574 = gm_l51;
                                                    uint64_t t575 = gm_l48;
                                                    uint64_t r576; bool o577 = __builtin_mul_overflow(t574, t575, &r576);
                                                    if (o577) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 86, 76);
                                                    uint64_t t578 = r576;
                                                    uint64_t t579 = gm_l51;
                                                    uint64_t r580; bool o581 = __builtin_add_overflow(t579, ((uint64_t)1ULL), &r580);
                                                    if (o581) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 86, 85);
                                                    uint64_t t582 = r580;
                                                    uint64_t t583 = gm_l48;
                                                    uint64_t r584; bool o585 = __builtin_mul_overflow(t582, t583, &r584);
                                                    if (o585) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 86, 84);
                                                    uint64_t t586 = r584;
                                                    uint64_t t587 = (uintptr_t)t578;
                                                    uint64_t t588 = (uintptr_t)t586;
                                                    if (t587 > t588 || t588 > (uintptr_t)t573) gm_trap_slice(t587, t588, t573, gm_srcns60k96jj1mt, 86, 71);
                                                    uint64_t t589 = ((uintptr_t)t586) - (uintptr_t)t578;
                                                    gm_b16_8 t590;
                                                    GM_ST(void *, (uint8_t *)&t590, (void *)(((uint8_t *)t572 + (uintptr_t)t578 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t590 + 8, (uintptr_t)(t589));
                                                    gm_b16_8 t591 = GM_LD(gm_b16_8, ((uint8_t *)&t590));
                                                    gm_f_copy_from_f7j6p05(t569, t591);
                                                }
                                                goto gm_lb67;
                                            }
gm_lb68:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 85, 9);
                                        }
gm_lb67:;
                                    }
gm_lb66:;
                                    uint64_t t592 = gm_l50;
                                    uint64_t t593 = (uint64_t)((uint64_t)t592 + (uint64_t)((uint64_t)1ULL));
                                    gm_l50 = t593;
                                }
                            }
gm_lb64:;
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l117 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l117 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l117 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l117 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l117 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l117 + 24, 0);
                                ((uint8_t *)&gm_l117)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l117 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb62;
                        }
gm_lb63:;
                        {
                            void * t594 = gm_l0;
                            gm_tl874t2atnlh3 t595 = gm_l1;
                            gm_b16_8 t596;
                            GM_ST(void *, (uint8_t *)&t596, (void *)(gm_spqlqjii789ln));
                            GM_ST(uintptr_t, (uint8_t *)&t596 + 8, (uintptr_t)(56));
                            gm_t76123gfet73g t597;
                            gm_f_trap_qh84l9d((void *)&t597, (void *)NULL, cx, NULL, t594, t595, t596);
                            if (gm_unw.kind) {
                                goto gm_ll130;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t597);
                            goto gm_fdone;
                        }
                        gm_l117 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
gm_lb62:;
                    memmove(((uint8_t *)&gm_l100), ((uint8_t *)&gm_l117), 32);
                    goto gm_lb1;
                }
gm_lb61:;
            }
            {
                {
                    {
                        {
                            uint8_t t599 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t600 = (uint8_t)(t599 == ((uint8_t)55ULL));
                            if (!t600) {
                                goto gm_lb71;
                            }
                            goto gm_lb70;
                        }
gm_lb71:;
                        {
                            uint8_t t601 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t602 = (uint8_t)(t601 == ((uint8_t)56ULL));
                            if (!t602) {
                                goto gm_lb72;
                            }
                            goto gm_lb70;
                        }
gm_lb72:;
                        {
                            uint8_t t603 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t604 = (uint8_t)(t603 == ((uint8_t)57ULL));
                            if (!t604) {
                                goto gm_lb73;
                            }
                            goto gm_lb70;
                        }
gm_lb73:;
                        goto gm_lb69;
                    }
gm_lb70:;
                    {
                        {
                            {
                                void * t607 = gm_l0;
                                gm_t88rcucg1b7uk t608 = gm_l4;
                                gm_f_kind_htv6093((void *)&gm_l120, t607, GM_CONV(gm_csguankko4lmhd, t608));
                            }
                            uint8_t t609 = GM_LD(uint8_t, (((uint8_t *)&gm_l120) + 0));
                            uint8_t t610 = (uint8_t)(t609 == ((uint8_t)11ULL));
                            if (!t610) {
                                goto gm_lb75;
                            }
                            uint64_t t611 = GM_LD(uint64_t, (((uint8_t *)&gm_l120) + 8));
                            gm_l52 = t611;
                            gm_t88rcucg1b7uk t612 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l120) + 8) + 8));
                            gm_l53 = t612;
                            {
                                void * t614 = gm_l0;
                                gm_t88rcucg1b7uk t615 = gm_l53;
                                uint64_t t616 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t614, t615);
                                if (gm_unw.kind) {
                                    goto gm_ll606;
                                }
                                uint64_t t617 = gm_f_us_cuv01fp(t616);
                                gm_l54 = t617;
                                {
                                    {
                                        uint8_t t618 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                        uint8_t t619 = (uint8_t)(t618 == ((uint8_t)55ULL));
                                        if (!t619) {
                                            goto gm_lb78;
                                        }
                                        gm_t15hmfia7l7vj t620;
                                        GM_ST(uint8_t, (uint8_t *)&t620 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t620 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t620 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t620 + 8, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t620 + 0), ((uint8_t)17ULL));
                                        gm_l55 = t620;
                                        goto gm_lb77;
                                    }
gm_lb78:;
                                    {
                                        uint8_t t621 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                        uint8_t t622 = (uint8_t)(t621 == ((uint8_t)56ULL));
                                        if (!t622) {
                                            goto gm_lb79;
                                        }
                                        gm_t15hmfia7l7vj t623;
                                        GM_ST(uint8_t, (uint8_t *)&t623 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t623 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t623 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t623 + 8, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t623 + 0), ((uint8_t)18ULL));
                                        gm_l55 = t623;
                                        goto gm_lb77;
                                    }
gm_lb79:;
                                    {
                                        gm_t15hmfia7l7vj t624;
                                        GM_ST(uint8_t, (uint8_t *)&t624 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t624 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t624 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t624 + 8, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t624 + 0), ((uint8_t)20ULL));
                                        gm_l55 = t624;
                                        goto gm_lb77;
                                    }
gm_lb80:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 92, 31);
                                }
gm_lb77:;
                                gm_trqfvmjtt4sij t625;
                                gm_f_list_fufbgf7((void *)&t625, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll606;
                                }
                                F.l56 = t625;
                                gm_l58 = ((uint64_t)0ULL);
                                uint64_t t626 = gm_l52;
                                uint64_t t627 = gm_f_us_cuv01fp(t626);
                                gm_l57 = t627;
                                {
                                    for (;;) {
                                        uint64_t t628 = gm_l58;
                                        uint64_t t629 = gm_l57;
                                        uint8_t t630 = (t628 < t629);
                                        if (!t630) {
                                            goto gm_lb81;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t631 = gm_l58;
                                                    gm_l59 = t631;
                                                    void * t632 = (void *)((uint8_t *)&F.l56);
                                                    gm_f_truncate_j7f0pmi(t632, ((uint64_t)0ULL));
                                                    gm_b16_8 t633 = gm_l6;
                                                    gm_l60 = t633;
                                                    gm_l61 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t634 = gm_l61;
                                                            uint64_t t635 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                                                            uint8_t t636 = (t634 < t635);
                                                            if (!t636) {
                                                                goto gm_lb86;
                                                            }
                                                            {
                                                                void * t637 = GM_LD(void *, ((uint8_t *)&gm_l60));
                                                                uint64_t t638 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                                                                uint64_t t639 = gm_l61;
                                                                {
                                                                    {
                                                                        gm_b16_8 t640 = GM_LD(gm_b16_8, (((uint8_t *)t637) + (uintptr_t)t639 * 16));
                                                                        gm_l62 = t640;
                                                                        void * t641 = (void *)((uint8_t *)&F.l56);
                                                                        void * t642 = GM_LD(void *, ((uint8_t *)&gm_l62));
                                                                        uint64_t t643 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                                                                        uint64_t t644 = gm_l59;
                                                                        uint64_t t645 = gm_l54;
                                                                        uint64_t r646; bool o647 = __builtin_mul_overflow(t644, t645, &r646);
                                                                        if (o647) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 101, 38);
                                                                        uint64_t t648 = r646;
                                                                        uint64_t t649 = gm_l59;
                                                                        uint64_t r650; bool o651 = __builtin_add_overflow(t649, ((uint64_t)1ULL), &r650);
                                                                        if (o651) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 101, 47);
                                                                        uint64_t t652 = r650;
                                                                        uint64_t t653 = gm_l54;
                                                                        uint64_t r654; bool o655 = __builtin_mul_overflow(t652, t653, &r654);
                                                                        if (o655) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 101, 46);
                                                                        uint64_t t656 = r654;
                                                                        uint64_t t657 = (uintptr_t)t648;
                                                                        uint64_t t658 = (uintptr_t)t656;
                                                                        if (t657 > t658 || t658 > (uintptr_t)t643) gm_trap_slice(t657, t658, t643, gm_srcns60k96jj1mt, 101, 36);
                                                                        uint64_t t659 = ((uintptr_t)t656) - (uintptr_t)t648;
                                                                        gm_b16_8 t660;
                                                                        GM_ST(void *, (uint8_t *)&t660, (void *)(((uint8_t *)t642 + (uintptr_t)t648 * 1)));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t660 + 8, (uintptr_t)(t659));
                                                                        gm_b0_1 t661 = gm_f_push_rluch9r((void *)NULL, cx, NULL, t641, t660);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ld613_1;
                                                                        }
                                                                        goto gm_lb89;
                                                                    }
gm_lb90:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 101, 13);
                                                                }
gm_lb89:;
                                                            }
gm_lb88:;
                                                            uint64_t t662 = gm_l61;
                                                            uint64_t t663 = (uint64_t)((uint64_t)t662 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l61 = t663;
                                                        }
                                                    }
gm_lb86:;
                                                    void * t664 = gm_l0;
                                                    gm_tl874t2atnlh3 t665 = gm_l1;
                                                    gm_t15hmfia7l7vj t666 = gm_l55;
                                                    gm_t88rcucg1b7uk t667 = gm_l53;
                                                    gm_t88rcucg1b7uk t668 = gm_l53;
                                                    gm_t88rcucg1b7uk t669 = gm_l53;
                                                    gm_b16_8 t670 = GM_LD(gm_b16_8, ((uint8_t *)&F.l56));
                                                    void * t671 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t672 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t673 = gm_l59;
                                                    uint64_t t674 = gm_l54;
                                                    uint64_t r675; bool o676 = __builtin_mul_overflow(t673, t674, &r675);
                                                    if (o676) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 102, 81);
                                                    uint64_t t677 = r675;
                                                    uint64_t t678 = gm_l59;
                                                    uint64_t r679; bool o680 = __builtin_add_overflow(t678, ((uint64_t)1ULL), &r679);
                                                    if (o680) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 102, 90);
                                                    uint64_t t681 = r679;
                                                    uint64_t t682 = gm_l54;
                                                    uint64_t r683; bool o684 = __builtin_mul_overflow(t681, t682, &r683);
                                                    if (o684) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 102, 89);
                                                    uint64_t t685 = r683;
                                                    uint64_t t686 = (uintptr_t)t677;
                                                    uint64_t t687 = (uintptr_t)t685;
                                                    if (t686 > t687 || t687 > (uintptr_t)t672) gm_trap_slice(t686, t687, t672, gm_srcns60k96jj1mt, 102, 77);
                                                    uint64_t t688 = ((uintptr_t)t685) - (uintptr_t)t677;
                                                    gm_b16_8 t689;
                                                    GM_ST(void *, (uint8_t *)&t689, (void *)(((uint8_t *)t671 + (uintptr_t)t677 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t689 + 8, (uintptr_t)(t688));
                                                    gm_f_apply_builtin_41dffti((void *)&gm_l121, (void *)NULL, cx, NULL, t664, t665, t666, t667, t668, t669, t670, t689);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld613_1;
                                                    }
                                                    uint8_t t690 = (uint8_t)!((((uint8_t *)&gm_l121))[0] != 0);
                                                    if (t690) {
                                                    } else {
                                                        gm_t76123gfet73g t691 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l121) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                                        ((uint8_t *)&F.ret)[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t691);
                                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                                        goto gm_ld613_1;
                                                    }
                                                    goto gm_lb84;
                                                }
gm_lb85:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 99, 9);
                                            }
gm_lb84:;
                                        }
gm_lb83:;
                                        uint64_t t692 = gm_l58;
                                        uint64_t t693 = (uint64_t)((uint64_t)t692 + (uint64_t)((uint64_t)1ULL));
                                        gm_l58 = t693;
                                    }
                                }
gm_lb81:;
                            }
                            {
                                void * t695 = (void *)((uint8_t *)&F.l56);
                                gm_f_deinit_tq06jtm(t695);
                            }
                            goto gm_ls696;
gm_ld613_1:;
                            {
                                gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                                void * t698 = (void *)((uint8_t *)&F.l56);
                                gm_f_deinit_tq06jtm(t698);
                                gm_unw = gm_saved;
                            }
                            goto gm_ll606;
gm_ls696:;
gm_lb76:;
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l119 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l119 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l119 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l119 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l119 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l119 + 24, 0);
                                ((uint8_t *)&gm_l119)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l119 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb74;
                        }
                        goto gm_ls699;
gm_ll606:;
                        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741898) {
                        gm_unw.kind = GM_NONE; goto gm_lb75; }
                        goto gm_ll605;
gm_ls699:;
gm_lb75:;
                        {
                            void * t700 = gm_l0;
                            gm_tl874t2atnlh3 t701 = gm_l1;
                            gm_b16_8 t702;
                            GM_ST(void *, (uint8_t *)&t702, (void *)(gm_scqqkvgm1j3cs));
                            GM_ST(uintptr_t, (uint8_t *)&t702 + 8, (uintptr_t)(64));
                            gm_t76123gfet73g t703;
                            gm_f_trap_qh84l9d((void *)&t703, (void *)NULL, cx, NULL, t700, t701, t702);
                            if (gm_unw.kind) {
                                goto gm_ll605;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t703);
                            goto gm_fdone;
                        }
                        gm_l119 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
                    goto gm_ls704;
gm_ll605:;
                    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741897) {
                    gm_unw.kind = GM_NONE; goto gm_lb74; }
                    goto gm_ll598;
gm_ls704:;
gm_lb74:;
                    memmove(((uint8_t *)&gm_l100), ((uint8_t *)&gm_l119), 32);
                    goto gm_lb1;
                }
                goto gm_ls705;
gm_ll598:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741892) {
                gm_unw.kind = GM_NONE; goto gm_lb69; }
                goto gm_ll130;
gm_ls705:;
gm_lb69:;
            }
            {
                {
                    uint8_t t706 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t707 = (uint8_t)(t706 == ((uint8_t)58ULL));
                    if (!t707) {
                        goto gm_lb91;
                    }
                    {
                        {
                            {
                                void * t708 = gm_l0;
                                gm_t88rcucg1b7uk t709 = gm_l4;
                                gm_f_kind_htv6093((void *)&gm_l123, t708, GM_CONV(gm_csguankko4lmhd, t709));
                            }
                            uint8_t t710 = GM_LD(uint8_t, (((uint8_t *)&gm_l123) + 0));
                            uint8_t t711 = (uint8_t)(t710 == ((uint8_t)11ULL));
                            if (!t711) {
                                goto gm_lb93;
                            }
                            uint64_t t712 = GM_LD(uint64_t, (((uint8_t *)&gm_l123) + 8));
                            gm_l63 = t712;
                            gm_t88rcucg1b7uk t713 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l123) + 8) + 8));
                            gm_l64 = t713;
                            {
                                {
                                    {
                                        void * t714 = gm_l0;
                                        gm_t88rcucg1b7uk t715 = gm_l3;
                                        gm_f_kind_htv6093((void *)&gm_l125, t714, GM_CONV(gm_csguankko4lmhd, t715));
                                    }
                                    uint8_t t716 = GM_LD(uint8_t, (((uint8_t *)&gm_l125) + 0));
                                    uint8_t t717 = (uint8_t)(t716 == ((uint8_t)11ULL));
                                    if (!t717) {
                                        goto gm_lb95;
                                    }
                                    gm_t88rcucg1b7uk t718 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l125) + 8) + 8));
                                    gm_l65 = t718;
                                    void * t719 = gm_l0;
                                    gm_t88rcucg1b7uk t720 = gm_l64;
                                    uint64_t t721 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t719, t720);
                                    if (gm_unw.kind) {
                                        goto gm_ll130;
                                    }
                                    uint64_t t722 = gm_f_us_cuv01fp(t721);
                                    gm_l66 = t722;
                                    void * t723 = gm_l0;
                                    gm_t88rcucg1b7uk t724 = gm_l65;
                                    uint64_t t725 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t723, t724);
                                    if (gm_unw.kind) {
                                        goto gm_ll130;
                                    }
                                    uint64_t t726 = gm_f_us_cuv01fp(t725);
                                    gm_l67 = t726;
                                    {
                                        void * t727 = gm_l0;
                                        gm_t88rcucg1b7uk t728 = gm_l65;
                                        gm_f_kind_htv6093((void *)&gm_l127, t727, GM_CONV(gm_csguankko4lmhd, t728));
                                    }
                                    {
                                        {
                                            uint8_t t729 = GM_LD(uint8_t, (((uint8_t *)&gm_l127) + 0));
                                            uint8_t t730 = (uint8_t)(t729 == ((uint8_t)3ULL));
                                            if (!t730) {
                                                goto gm_lb97;
                                            }
                                            gm_l126 = ((uint8_t)1);
                                            goto gm_lb96;
                                        }
gm_lb97:;
                                        {
                                            gm_l126 = ((uint8_t)0);
                                            goto gm_lb96;
                                        }
gm_lb98:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 110, 31);
                                    }
gm_lb96:;
                                    uint8_t t731 = gm_l126;
                                    if (t731) {
                                        gm_t15hmfia7l7vj t732;
                                        GM_ST(uint8_t, (uint8_t *)&t732 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t732 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t732 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t732 + 8, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t732 + 0), ((uint8_t)3ULL));
                                        gm_l68 = t732;
                                    } else {
                                        gm_t15hmfia7l7vj t733;
                                        GM_ST(uint8_t, (uint8_t *)&t733 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t733 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t733 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t733 + 8, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t733 + 0), ((uint8_t)0ULL));
                                        gm_l68 = t733;
                                    }
                                    gm_l70 = ((uint64_t)0ULL);
                                    uint64_t t734 = gm_l63;
                                    uint64_t t735 = gm_f_us_cuv01fp(t734);
                                    gm_l69 = t735;
                                    {
                                        for (;;) {
                                            uint64_t t736 = gm_l70;
                                            uint64_t t737 = gm_l69;
                                            uint8_t t738 = (t736 < t737);
                                            if (!t738) {
                                                goto gm_lb99;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t739 = gm_l70;
                                                        gm_l71 = t739;
                                                        void * t740 = gm_l0;
                                                        gm_tl874t2atnlh3 t741 = gm_l1;
                                                        gm_t15hmfia7l7vj t742 = gm_l68;
                                                        gm_t88rcucg1b7uk t743 = gm_l64;
                                                        gm_t88rcucg1b7uk t744 = gm_l65;
                                                        void * t745 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                        uint64_t t746 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t746)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t746, gm_srcns60k96jj1mt, 111, 64);
                                                        void * t747 = GM_LD(void *, (((uint8_t *)t745) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                        uint64_t t748 = GM_LD(uint64_t, ((((uint8_t *)t745) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                                        uint64_t t749 = gm_l71;
                                                        uint64_t t750 = gm_l66;
                                                        uint64_t r751; bool o752 = __builtin_mul_overflow(t749, t750, &r751);
                                                        if (o752) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 111, 69);
                                                        uint64_t t753 = r751;
                                                        uint64_t t754 = gm_l71;
                                                        uint64_t r755; bool o756 = __builtin_add_overflow(t754, ((uint64_t)1ULL), &r755);
                                                        if (o756) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 111, 79);
                                                        uint64_t t757 = r755;
                                                        uint64_t t758 = gm_l66;
                                                        uint64_t r759; bool o760 = __builtin_mul_overflow(t757, t758, &r759);
                                                        if (o760) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 111, 78);
                                                        uint64_t t761 = r759;
                                                        uint64_t t762 = (uintptr_t)t753;
                                                        uint64_t t763 = (uintptr_t)t761;
                                                        if (t762 > t763 || t763 > (uintptr_t)t748) gm_trap_slice(t762, t763, t748, gm_srcns60k96jj1mt, 111, 64);
                                                        uint64_t t764 = ((uintptr_t)t761) - (uintptr_t)t753;
                                                        gm_b16_8 t765;
                                                        GM_ST(void *, (uint8_t *)&t765, (void *)(((uint8_t *)t747 + (uintptr_t)t753 * 1)));
                                                        GM_ST(uintptr_t, (uint8_t *)&t765 + 8, (uintptr_t)(t764));
                                                        gm_b16_8 t766 = GM_LD(gm_b16_8, ((uint8_t *)&t765));
                                                        void * t767 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                        uint64_t t768 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                        uint64_t t769 = gm_l71;
                                                        uint64_t t770 = gm_l67;
                                                        uint64_t r771; bool o772 = __builtin_mul_overflow(t769, t770, &r771);
                                                        if (o772) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 111, 98);
                                                        uint64_t t773 = r771;
                                                        uint64_t t774 = gm_l71;
                                                        uint64_t r775; bool o776 = __builtin_add_overflow(t774, ((uint64_t)1ULL), &r775);
                                                        if (o776) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 111, 108);
                                                        uint64_t t777 = r775;
                                                        uint64_t t778 = gm_l67;
                                                        uint64_t r779; bool o780 = __builtin_mul_overflow(t777, t778, &r779);
                                                        if (o780) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 111, 107);
                                                        uint64_t t781 = r779;
                                                        uint64_t t782 = (uintptr_t)t773;
                                                        uint64_t t783 = (uintptr_t)t781;
                                                        if (t782 > t783 || t783 > (uintptr_t)t768) gm_trap_slice(t782, t783, t768, gm_srcns60k96jj1mt, 111, 94);
                                                        uint64_t t784 = ((uintptr_t)t781) - (uintptr_t)t773;
                                                        gm_b16_8 t785;
                                                        GM_ST(void *, (uint8_t *)&t785, (void *)(((uint8_t *)t767 + (uintptr_t)t773 * 1)));
                                                        GM_ST(uintptr_t, (uint8_t *)&t785 + 8, (uintptr_t)(t784));
                                                        gm_f_convert_is6an2k((void *)&gm_l128, (void *)NULL, cx, NULL, t740, t741, t742, t743, t744, t766, t785);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll130;
                                                        }
                                                        uint8_t t786 = (uint8_t)!((((uint8_t *)&gm_l128))[0] != 0);
                                                        if (t786) {
                                                        } else {
                                                            gm_t76123gfet73g t787 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l128) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t787);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb102;
                                                    }
gm_lb103:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 111, 9);
                                                }
gm_lb102:;
                                            }
gm_lb101:;
                                            uint64_t t788 = gm_l70;
                                            uint64_t t789 = (uint64_t)((uint64_t)t788 + (uint64_t)((uint64_t)1ULL));
                                            gm_l70 = t789;
                                        }
                                    }
gm_lb99:;
                                    {
                                        GM_ST(uint8_t, (uint8_t *)&gm_l124 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&gm_l124 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&gm_l124 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&gm_l124 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&gm_l124 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&gm_l124 + 24, 0);
                                        ((uint8_t *)&gm_l124)[0] = 0;
                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l124 + 8), GM_ZERO(gm_b0_1));
                                    }
                                    goto gm_lb94;
                                }
gm_lb95:;
                                {
                                    void * t790 = gm_l0;
                                    gm_tl874t2atnlh3 t791 = gm_l1;
                                    gm_b16_8 t792;
                                    GM_ST(void *, (uint8_t *)&t792, (void *)(gm_smsrao7h22muv));
                                    GM_ST(uintptr_t, (uint8_t *)&t792 + 8, (uintptr_t)(60));
                                    gm_t76123gfet73g t793;
                                    gm_f_trap_qh84l9d((void *)&t793, (void *)NULL, cx, NULL, t790, t791, t792);
                                    if (gm_unw.kind) {
                                        goto gm_ll130;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t793);
                                    goto gm_fdone;
                                }
                                gm_l124 = GM_ZERO(gm_tcfa6l7reoosn);
                            }
gm_lb94:;
                            {
                                memmove(((uint8_t *)&gm_l122), ((uint8_t *)&gm_l124), 32);
                            }
                            goto gm_lb92;
                        }
gm_lb93:;
                        {
                            void * t794 = gm_l0;
                            gm_tl874t2atnlh3 t795 = gm_l1;
                            gm_b16_8 t796;
                            GM_ST(void *, (uint8_t *)&t796, (void *)(gm_spnr4ftjbm9m9));
                            GM_ST(uintptr_t, (uint8_t *)&t796 + 8, (uintptr_t)(60));
                            gm_t76123gfet73g t797;
                            gm_f_trap_qh84l9d((void *)&t797, (void *)NULL, cx, NULL, t794, t795, t796);
                            if (gm_unw.kind) {
                                goto gm_ll130;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t797);
                            goto gm_fdone;
                        }
                        gm_l122 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
gm_lb92:;
                    memmove(((uint8_t *)&gm_l100), ((uint8_t *)&gm_l122), 32);
                    goto gm_lb1;
                }
gm_lb91:;
            }
            {
                {
                    uint8_t t798 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t799 = (uint8_t)(t798 == ((uint8_t)59ULL));
                    if (!t799) {
                        goto gm_lb104;
                    }
                    gm_t9qkh0rsooc8d t800 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 4));
                    gm_l72 = t800;
                    {
                        {
                            {
                                void * t801 = gm_l0;
                                gm_t88rcucg1b7uk t802 = gm_l4;
                                gm_f_kind_htv6093((void *)&gm_l130, t801, GM_CONV(gm_csguankko4lmhd, t802));
                            }
                            uint8_t t803 = GM_LD(uint8_t, (((uint8_t *)&gm_l130) + 0));
                            uint8_t t804 = (uint8_t)(t803 == ((uint8_t)11ULL));
                            if (!t804) {
                                goto gm_lb106;
                            }
                            uint64_t t805 = GM_LD(uint64_t, (((uint8_t *)&gm_l130) + 8));
                            gm_l73 = t805;
                            gm_t88rcucg1b7uk t806 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l130) + 8) + 8));
                            gm_l74 = t806;
                            {
                                {
                                    {
                                        void * t807 = gm_l0;
                                        gm_t88rcucg1b7uk t808 = gm_l3;
                                        gm_f_kind_htv6093((void *)&gm_l132, t807, GM_CONV(gm_csguankko4lmhd, t808));
                                    }
                                    uint8_t t809 = GM_LD(uint8_t, (((uint8_t *)&gm_l132) + 0));
                                    uint8_t t810 = (uint8_t)(t809 == ((uint8_t)11ULL));
                                    if (!t810) {
                                        goto gm_lb108;
                                    }
                                    gm_t88rcucg1b7uk t811 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l132) + 8) + 8));
                                    gm_l75 = t811;
                                    void * t812 = gm_l0;
                                    gm_t88rcucg1b7uk t813 = gm_l74;
                                    uint64_t t814 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t812, t813);
                                    if (gm_unw.kind) {
                                        goto gm_ll130;
                                    }
                                    uint64_t t815 = gm_f_us_cuv01fp(t814);
                                    gm_l76 = t815;
                                    void * t816 = gm_l0;
                                    gm_t88rcucg1b7uk t817 = gm_l75;
                                    uint64_t t818 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t816, t817);
                                    if (gm_unw.kind) {
                                        goto gm_ll130;
                                    }
                                    uint64_t t819 = gm_f_us_cuv01fp(t818);
                                    gm_l77 = t819;
                                    gm_t9qkh0rsooc8d t820 = gm_l72;
                                    gm_t15hmfia7l7vj t821 = gm_f_lane_scalar_hgnqjfe(t820);
                                    gm_l78 = t821;
                                    gm_l80 = ((uint64_t)0ULL);
                                    uint64_t t822 = gm_l73;
                                    uint64_t t823 = gm_f_us_cuv01fp(t822);
                                    gm_l79 = t823;
                                    {
                                        for (;;) {
                                            uint64_t t824 = gm_l80;
                                            uint64_t t825 = gm_l79;
                                            uint8_t t826 = (t824 < t825);
                                            if (!t826) {
                                                goto gm_lb109;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t827 = gm_l80;
                                                        gm_l81 = t827;
                                                        void * t828 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                        uint64_t t829 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t829)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t829, gm_srcns60k96jj1mt, 120, 18);
                                                        void * t830 = GM_LD(void *, (((uint8_t *)t828) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                        uint64_t t831 = GM_LD(uint64_t, ((((uint8_t *)t828) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                                        uint64_t t832 = gm_l81;
                                                        uint64_t t833 = gm_l76;
                                                        uint64_t r834; bool o835 = __builtin_mul_overflow(t832, t833, &r834);
                                                        if (o835) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 120, 23);
                                                        uint64_t t836 = r834;
                                                        uint64_t t837 = gm_l81;
                                                        uint64_t r838; bool o839 = __builtin_add_overflow(t837, ((uint64_t)1ULL), &r838);
                                                        if (o839) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 120, 33);
                                                        uint64_t t840 = r838;
                                                        uint64_t t841 = gm_l76;
                                                        uint64_t r842; bool o843 = __builtin_mul_overflow(t840, t841, &r842);
                                                        if (o843) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 120, 32);
                                                        uint64_t t844 = r842;
                                                        uint64_t t845 = (uintptr_t)t836;
                                                        uint64_t t846 = (uintptr_t)t844;
                                                        if (t845 > t846 || t846 > (uintptr_t)t831) gm_trap_slice(t845, t846, t831, gm_srcns60k96jj1mt, 120, 18);
                                                        uint64_t t847 = ((uintptr_t)t844) - (uintptr_t)t836;
                                                        gm_b16_8 t848;
                                                        GM_ST(void *, (uint8_t *)&t848, (void *)(((uint8_t *)t830 + (uintptr_t)t836 * 1)));
                                                        GM_ST(uintptr_t, (uint8_t *)&t848 + 8, (uintptr_t)(t847));
                                                        gm_l82 = t848;
                                                        void * t849 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                        uint64_t t850 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                        uint64_t t851 = gm_l81;
                                                        uint64_t t852 = gm_l77;
                                                        uint64_t r853; bool o854 = __builtin_mul_overflow(t851, t852, &r853);
                                                        if (o854) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 121, 22);
                                                        uint64_t t855 = r853;
                                                        uint64_t t856 = gm_l81;
                                                        uint64_t r857; bool o858 = __builtin_add_overflow(t856, ((uint64_t)1ULL), &r857);
                                                        if (o858) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 121, 32);
                                                        uint64_t t859 = r857;
                                                        uint64_t t860 = gm_l77;
                                                        uint64_t r861; bool o862 = __builtin_mul_overflow(t859, t860, &r861);
                                                        if (o862) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 121, 31);
                                                        uint64_t t863 = r861;
                                                        uint64_t t864 = (uintptr_t)t855;
                                                        uint64_t t865 = (uintptr_t)t863;
                                                        if (t864 > t865 || t865 > (uintptr_t)t850) gm_trap_slice(t864, t865, t850, gm_srcns60k96jj1mt, 121, 18);
                                                        uint64_t t866 = ((uintptr_t)t863) - (uintptr_t)t855;
                                                        gm_b16_8 t867;
                                                        GM_ST(void *, (uint8_t *)&t867, (void *)(((uint8_t *)t849 + (uintptr_t)t855 * 1)));
                                                        GM_ST(uintptr_t, (uint8_t *)&t867 + 8, (uintptr_t)(t866));
                                                        gm_l83 = t867;
                                                        gm_t9qkh0rsooc8d t868 = gm_l72;
                                                        uint8_t t869 = GM_LD(uint8_t, (((uint8_t *)&t868) + 0));
                                                        uint8_t t870 = (uint8_t)((t869 == ((uint8_t)0ULL)));
                                                        gm_t9qkh0rsooc8d t871;
                                                        GM_ST(uint8_t, ((uint8_t *)&t871 + 0), ((uint8_t)0ULL));
                                                        if (t870) {
                                                            gm_b16_8 t872 = gm_l82;
                                                            gm_tpmdr2hmdhsqr t873;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t873 + 0), t872);
                                                            gm_l84 = t873;
                                                            void * t874 = gm_l0;
                                                            gm_tl874t2atnlh3 t875 = gm_l1;
                                                            gm_t15hmfia7l7vj t876 = gm_l78;
                                                            gm_t88rcucg1b7uk t877 = gm_l75;
                                                            gm_t88rcucg1b7uk t878 = gm_l74;
                                                            gm_t88rcucg1b7uk t879 = gm_l74;
                                                            void * t880 = (void *)((uint8_t *)&gm_l84);
                                                            uint64_t t881 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t882;
                                                            GM_ST(void *, (uint8_t *)&t882, (void *)(((uint8_t *)t880 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t882 + 8, (uintptr_t)(t881));
                                                            gm_b16_8 t883 = gm_l83;
                                                            gm_f_apply_builtin_41dffti((void *)&gm_l133, (void *)NULL, cx, NULL, t874, t875, t876, t877, t878, t879, t882, t883);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll130;
                                                            }
                                                            uint8_t t884 = (uint8_t)!((((uint8_t *)&gm_l133))[0] != 0);
                                                            if (t884) {
                                                            } else {
                                                                gm_t76123gfet73g t885 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l133) + 8));
                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t885);
                                                                goto gm_fdone;
                                                            }
                                                        } else {
                                                            void * t886 = gm_l0;
                                                            gm_tl874t2atnlh3 t887 = gm_l1;
                                                            gm_t15hmfia7l7vj t888 = gm_l78;
                                                            gm_t88rcucg1b7uk t889 = gm_l74;
                                                            gm_t88rcucg1b7uk t890 = gm_l75;
                                                            gm_b16_8 t891 = gm_l82;
                                                            gm_b16_8 t892 = GM_LD(gm_b16_8, ((uint8_t *)&t891));
                                                            gm_b16_8 t893 = gm_l83;
                                                            gm_f_convert_is6an2k((void *)&gm_l134, (void *)NULL, cx, NULL, t886, t887, t888, t889, t890, t892, t893);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll130;
                                                            }
                                                            uint8_t t894 = (uint8_t)!((((uint8_t *)&gm_l134))[0] != 0);
                                                            if (t894) {
                                                            } else {
                                                                gm_t76123gfet73g t895 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l134) + 8));
                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t895);
                                                                goto gm_fdone;
                                                            }
                                                        }
                                                        goto gm_lb112;
                                                    }
gm_lb113:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 119, 9);
                                                }
gm_lb112:;
                                            }
gm_lb111:;
                                            uint64_t t896 = gm_l80;
                                            uint64_t t897 = (uint64_t)((uint64_t)t896 + (uint64_t)((uint64_t)1ULL));
                                            gm_l80 = t897;
                                        }
                                    }
gm_lb109:;
                                    {
                                        GM_ST(uint8_t, (uint8_t *)&gm_l131 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&gm_l131 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&gm_l131 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&gm_l131 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&gm_l131 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&gm_l131 + 24, 0);
                                        ((uint8_t *)&gm_l131)[0] = 0;
                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l131 + 8), GM_ZERO(gm_b0_1));
                                    }
                                    goto gm_lb107;
                                }
gm_lb108:;
                                {
                                    void * t898 = gm_l0;
                                    gm_tl874t2atnlh3 t899 = gm_l1;
                                    gm_b16_8 t900;
                                    GM_ST(void *, (uint8_t *)&t900, (void *)(gm_so6lu2e8ofi9v));
                                    GM_ST(uintptr_t, (uint8_t *)&t900 + 8, (uintptr_t)(68));
                                    gm_t76123gfet73g t901;
                                    gm_f_trap_qh84l9d((void *)&t901, (void *)NULL, cx, NULL, t898, t899, t900);
                                    if (gm_unw.kind) {
                                        goto gm_ll130;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t901);
                                    goto gm_fdone;
                                }
                                gm_l131 = GM_ZERO(gm_tcfa6l7reoosn);
                            }
gm_lb107:;
                            {
                                memmove(((uint8_t *)&gm_l129), ((uint8_t *)&gm_l131), 32);
                            }
                            goto gm_lb105;
                        }
gm_lb106:;
                        {
                            void * t902 = gm_l0;
                            gm_tl874t2atnlh3 t903 = gm_l1;
                            gm_b16_8 t904;
                            GM_ST(void *, (uint8_t *)&t904, (void *)(gm_scqqkvgm1j3cs));
                            GM_ST(uintptr_t, (uint8_t *)&t904 + 8, (uintptr_t)(64));
                            gm_t76123gfet73g t905;
                            gm_f_trap_qh84l9d((void *)&t905, (void *)NULL, cx, NULL, t902, t903, t904);
                            if (gm_unw.kind) {
                                goto gm_ll130;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t905);
                            goto gm_fdone;
                        }
                        gm_l129 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
gm_lb105:;
                    memmove(((uint8_t *)&gm_l100), ((uint8_t *)&gm_l129), 32);
                    goto gm_lb1;
                }
gm_lb104:;
            }
            {
                {
                    uint8_t t906 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t907 = (uint8_t)(t906 == ((uint8_t)60ULL));
                    if (!t907) {
                        goto gm_lb114;
                    }
                    uint8_t t908 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 4));
                    gm_l85 = t908;
                    {
                        {
                            {
                                void * t909 = gm_l0;
                                gm_t88rcucg1b7uk t910 = gm_l4;
                                gm_f_kind_htv6093((void *)&gm_l136, t909, GM_CONV(gm_csguankko4lmhd, t910));
                            }
                            uint8_t t911 = GM_LD(uint8_t, (((uint8_t *)&gm_l136) + 0));
                            uint8_t t912 = (uint8_t)(t911 == ((uint8_t)11ULL));
                            if (!t912) {
                                goto gm_lb116;
                            }
                            uint64_t t913 = GM_LD(uint64_t, (((uint8_t *)&gm_l136) + 8));
                            gm_l86 = t913;
                            gm_t88rcucg1b7uk t914 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l136) + 8) + 8));
                            gm_l87 = t914;
                            void * t915 = gm_l0;
                            gm_t88rcucg1b7uk t916 = gm_l87;
                            uint64_t t917 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t915, t916);
                            if (gm_unw.kind) {
                                goto gm_ll130;
                            }
                            uint64_t t918 = gm_f_us_cuv01fp(t917);
                            gm_l88 = t918;
                            uint8_t t919 = gm_l85;
                            uint64_t t920 = (uint64_t)t919;
                            uint64_t t921 = gm_f_us_cuv01fp(t920);
                            gm_l89 = t921;
                            uint64_t t922 = gm_l89;
                            gm_l91 = t922;
                            uint64_t t923 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            gm_l90 = t923;
                            {
                                for (;;) {
                                    uint64_t t924 = gm_l91;
                                    uint64_t t925 = gm_l90;
                                    uint8_t t926 = (t924 < t925);
                                    if (!t926) {
                                        goto gm_lb117;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t927 = gm_l91;
                                                gm_l92 = t927;
                                                void * t928 = gm_l0;
                                                void * t929 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                uint64_t t930 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                uint64_t t931 = gm_l92;
                                                gm_b16_8 t932 = GM_LD(gm_b16_8, (((uint8_t *)t929) + (uintptr_t)t931 * 16));
                                                gm_b16_8 t933 = GM_LD(gm_b16_8, ((uint8_t *)&t932));
                                                uint64_t t934 = gm_f_get_u64_tgpb2vh(t928, t933);
                                                uint64_t t935 = gm_f_us_cuv01fp(t934);
                                                gm_l93 = t935;
                                                uint64_t t936 = gm_l93;
                                                uint64_t t937 = gm_l89;
                                                uint64_t t938 = gm_l86;
                                                uint64_t t939 = gm_f_us_cuv01fp(t938);
                                                uint64_t r940; bool o941 = __builtin_mul_overflow(t937, t939, &r940);
                                                if (o941) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 136, 21);
                                                uint64_t t942 = r940;
                                                uint8_t t943 = (t936 >= t942);
                                                if (t943) {
                                                    void * t944 = gm_l0;
                                                    gm_tl874t2atnlh3 t945 = gm_l1;
                                                    gm_b16_8 t946;
                                                    GM_ST(void *, (uint8_t *)&t946, (void *)(gm_ssvci9220kuoj));
                                                    GM_ST(uintptr_t, (uint8_t *)&t946 + 8, (uintptr_t)(44));
                                                    gm_t76123gfet73g t947;
                                                    gm_f_trap_qh84l9d((void *)&t947, (void *)NULL, cx, NULL, t944, t945, t946);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll130;
                                                    }
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t947);
                                                    goto gm_fdone;
                                                }
                                                void * t948 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                uint64_t t949 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                uint64_t t950 = gm_l93;
                                                uint64_t t951 = gm_l86;
                                                uint64_t t952 = gm_f_us_cuv01fp(t951);
                                                if (t952 == 0) gm_trap("division by zero", gm_srcns60k96jj1mt, 137, 22);
                                                uint64_t t953 = (uint64_t)(t950 / t952);
                                                if ((uintptr_t)t953 >= (uintptr_t)(t949)) gm_trap_index((uintptr_t)t953, t949, gm_srcns60k96jj1mt, 137, 20);
                                                gm_b16_8 t954 = GM_LD(gm_b16_8, (((uint8_t *)t948) + (uintptr_t)t953 * 16));
                                                gm_l94 = t954;
                                                uint64_t t955 = gm_l93;
                                                uint64_t t956 = gm_l86;
                                                uint64_t t957 = gm_f_us_cuv01fp(t956);
                                                if (t957 == 0) gm_trap("division by zero", gm_srcns60k96jj1mt, 138, 18);
                                                uint64_t t958 = (uint64_t)(t955 % t957);
                                                gm_l95 = t958;
                                                void * t959 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                uint64_t t960 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                uint64_t t961 = gm_l92;
                                                uint64_t t962 = gm_l89;
                                                uint64_t x965 = t961;
                                                uint64_t r963 = (uint64_t)(x965 - t962); bool o964 = r963 > x965;
                                                if (o964) gm_trap("integer overflow in `-`", gm_srcns60k96jj1mt, 139, 18);
                                                uint64_t t966 = r963;
                                                uint64_t t967 = gm_l88;
                                                uint64_t r968; bool o969 = __builtin_mul_overflow(t966, t967, &r968);
                                                if (o969) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 139, 17);
                                                uint64_t t970 = r968;
                                                uint64_t t971 = gm_l92;
                                                uint64_t t972 = gm_l89;
                                                uint64_t x975 = t971;
                                                uint64_t r973 = (uint64_t)(x975 - t972); bool o974 = r973 > x975;
                                                if (o974) gm_trap("integer overflow in `-`", gm_srcns60k96jj1mt, 139, 34);
                                                uint64_t t976 = r973;
                                                uint64_t r977; bool o978 = __builtin_add_overflow(t976, ((uint64_t)1ULL), &r977);
                                                if (o978) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 139, 34);
                                                uint64_t t979 = r977;
                                                uint64_t t980 = gm_l88;
                                                uint64_t r981; bool o982 = __builtin_mul_overflow(t979, t980, &r981);
                                                if (o982) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 139, 33);
                                                uint64_t t983 = r981;
                                                uint64_t t984 = (uintptr_t)t970;
                                                uint64_t t985 = (uintptr_t)t983;
                                                if (t984 > t985 || t985 > (uintptr_t)t960) gm_trap_slice(t984, t985, t960, gm_srcns60k96jj1mt, 139, 13);
                                                uint64_t t986 = ((uintptr_t)t983) - (uintptr_t)t970;
                                                gm_b16_8 t987;
                                                GM_ST(void *, (uint8_t *)&t987, (void *)(((uint8_t *)t959 + (uintptr_t)t970 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t987 + 8, (uintptr_t)(t986));
                                                void * t988 = GM_LD(void *, ((uint8_t *)&gm_l94));
                                                uint64_t t989 = GM_LD(uint64_t, (((uint8_t *)&gm_l94) + 8));
                                                uint64_t t990 = gm_l95;
                                                uint64_t t991 = gm_l88;
                                                uint64_t r992; bool o993 = __builtin_mul_overflow(t990, t991, &r992);
                                                if (o993) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 139, 67);
                                                uint64_t t994 = r992;
                                                uint64_t t995 = gm_l95;
                                                uint64_t r996; bool o997 = __builtin_add_overflow(t995, ((uint64_t)1ULL), &r996);
                                                if (o997) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 139, 76);
                                                uint64_t t998 = r996;
                                                uint64_t t999 = gm_l88;
                                                uint64_t r1000; bool o1001 = __builtin_mul_overflow(t998, t999, &r1000);
                                                if (o1001) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 139, 75);
                                                uint64_t t1002 = r1000;
                                                uint64_t t1003 = (uintptr_t)t994;
                                                uint64_t t1004 = (uintptr_t)t1002;
                                                if (t1003 > t1004 || t1004 > (uintptr_t)t989) gm_trap_slice(t1003, t1004, t989, gm_srcns60k96jj1mt, 139, 63);
                                                uint64_t t1005 = ((uintptr_t)t1002) - (uintptr_t)t994;
                                                gm_b16_8 t1006;
                                                GM_ST(void *, (uint8_t *)&t1006, (void *)(((uint8_t *)t988 + (uintptr_t)t994 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t1006 + 8, (uintptr_t)(t1005));
                                                gm_b16_8 t1007 = GM_LD(gm_b16_8, ((uint8_t *)&t1006));
                                                gm_f_copy_from_f7j6p05(t987, t1007);
                                                goto gm_lb120;
                                            }
gm_lb121:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 134, 9);
                                        }
gm_lb120:;
                                    }
gm_lb119:;
                                    uint64_t t1008 = gm_l91;
                                    uint64_t t1009 = (uint64_t)((uint64_t)t1008 + (uint64_t)((uint64_t)1ULL));
                                    gm_l91 = t1009;
                                }
                            }
gm_lb117:;
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l135 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l135 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l135 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l135 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l135 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l135 + 24, 0);
                                ((uint8_t *)&gm_l135)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l135 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb115;
                        }
gm_lb116:;
                        {
                            void * t1010 = gm_l0;
                            gm_tl874t2atnlh3 t1011 = gm_l1;
                            gm_b16_8 t1012;
                            GM_ST(void *, (uint8_t *)&t1012, (void *)(gm_s1tv0n9hk7497));
                            GM_ST(uintptr_t, (uint8_t *)&t1012 + 8, (uintptr_t)(57));
                            gm_t76123gfet73g t1013;
                            gm_f_trap_qh84l9d((void *)&t1013, (void *)NULL, cx, NULL, t1010, t1011, t1012);
                            if (gm_unw.kind) {
                                goto gm_ll130;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t1013);
                            goto gm_fdone;
                        }
                        gm_l135 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
gm_lb115:;
                    memmove(((uint8_t *)&gm_l100), ((uint8_t *)&gm_l135), 32);
                    goto gm_lb1;
                }
gm_lb114:;
            }
            {
                {
                    uint8_t t1014 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t1015 = (uint8_t)(t1014 == ((uint8_t)61ULL));
                    if (!t1015) {
                        goto gm_lb122;
                    }
                    gm_l97 = ((uint64_t)0ULL);
                    uint64_t t1016 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    gm_l96 = t1016;
                    {
                        for (;;) {
                            uint64_t t1017 = gm_l97;
                            uint64_t t1018 = gm_l96;
                            uint8_t t1019 = (t1017 < t1018);
                            if (!t1019) {
                                goto gm_lb123;
                            }
                            {
                                {
                                    {
                                        uint64_t t1020 = gm_l97;
                                        gm_l98 = t1020;
                                        void * t1021 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t1022 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1022)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1022, gm_srcns60k96jj1mt, 144, 21);
                                        void * t1023 = GM_LD(void *, (((uint8_t *)t1021) + (uintptr_t)((uint64_t)1ULL) * 16));
                                        uint64_t t1024 = GM_LD(uint64_t, ((((uint8_t *)t1021) + (uintptr_t)((uint64_t)1ULL) * 16) + 8));
                                        uint64_t t1025 = gm_l98;
                                        if ((uintptr_t)t1025 >= (uintptr_t)(t1024)) gm_trap_index((uintptr_t)t1025, t1024, gm_srcns60k96jj1mt, 144, 21);
                                        uint8_t t1026 = GM_LD(uint8_t, (((uint8_t *)t1023) + (uintptr_t)t1025 * 1));
                                        uint64_t t1027 = (uint64_t)t1026;
                                        uint64_t t1028 = gm_f_us_cuv01fp(t1027);
                                        gm_l99 = t1028;
                                        void * t1029 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                        uint64_t t1030 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint64_t t1031 = gm_l98;
                                        uint64_t t1032 = gm_l99;
                                        uint64_t t1033 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint8_t t1034 = (t1032 < t1033);
                                        if (t1034) {
                                            void * t1035 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                            uint64_t t1036 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t1036)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t1036, gm_srcns60k96jj1mt, 145, 40);
                                            void * t1037 = GM_LD(void *, (((uint8_t *)t1035) + (uintptr_t)((uint64_t)0ULL) * 16));
                                            uint64_t t1038 = GM_LD(uint64_t, ((((uint8_t *)t1035) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                            uint64_t t1039 = gm_l99;
                                            if ((uintptr_t)t1039 >= (uintptr_t)(t1038)) gm_trap_index((uintptr_t)t1039, t1038, gm_srcns60k96jj1mt, 145, 40);
                                            uint8_t t1040 = GM_LD(uint8_t, (((uint8_t *)t1037) + (uintptr_t)t1039 * 1));
                                            gm_l137 = t1040;
                                        } else {
                                            gm_l137 = ((uint8_t)0ULL);
                                        }
                                        uint8_t t1041 = gm_l137;
                                        GM_ST(uint8_t, (((uint8_t *)t1029) + (uintptr_t)t1031 * 1), t1041);
                                        goto gm_lb126;
                                    }
gm_lb127:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 143, 9);
                                }
gm_lb126:;
                            }
gm_lb125:;
                            uint64_t t1042 = gm_l97;
                            uint64_t t1043 = (uint64_t)((uint64_t)t1042 + (uint64_t)((uint64_t)1ULL));
                            gm_l97 = t1043;
                        }
                    }
gm_lb123:;
                    GM_ST(uint8_t, (uint8_t *)&gm_l100 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l100 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l100 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l100 + 24, 0);
                    ((uint8_t *)&gm_l100)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l100 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb122:;
                {
                    {
                        void * t1044 = gm_l0;
                        gm_tl874t2atnlh3 t1045 = gm_l1;
                        gm_b16_8 t1046;
                        GM_ST(void *, (uint8_t *)&t1046, (void *)(gm_s5e5797b1jurs));
                        GM_ST(uintptr_t, (uint8_t *)&t1046 + 8, (uintptr_t)(19));
                        gm_t76123gfet73g t1047;
                        gm_f_unsupported_70vvk1e((void *)&t1047, (void *)NULL, cx, NULL, t1044, t1045, t1046);
                        if (gm_unw.kind) {
                            goto gm_ll130;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l100 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l100 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l100 + 4, 0);
                        ((uint8_t *)&gm_l100)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l100 + 8), t1047);
                    }
                    goto gm_lb1;
                }
gm_lb128:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 6, 137);
            }
        }
        goto gm_ls1048;
gm_ll130:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741824) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        goto gm_lad;
gm_ls1048:;
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l100), 32);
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
