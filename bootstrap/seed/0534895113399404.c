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

/* GM_TLS_VAR: a thread-local variable that generated code uses often, so that access to it has
 * to be fast and, for the native back end, has to be where that looks for it. On Windows, GCC
 * versions before 16 find a thread-local variable by a call into their library. These are in the
 * system's own thread-local storage instead, as the variables of other compilers are: in the
 * section .tls$, whose copy for the thread the array at gs:0x58 has. Each has a macro of its
 * name. */
#if defined(_WIN32) && defined(__x86_64__) && !defined(__clang__)
#define GM_TLS_NEAR 1
#define GM_TLS_VAR(type, name) type name##_tls __asm__(#name) __attribute__((section(".tls$"), used))
#define GM_TLS_AT(type, name) (*(type *)__extension__({ \
    char *gm_tls_p; \
    void **gm_tls_all; \
    __asm__("movl _tls_index(%%rip), %k0\n\tmovq %%gs:0x58, %1\n\tmovq (%1,%0,8), %0\n\tleaq " name "@SECREL32(%0), %0" \
            : "=&r"(gm_tls_p), "=&r"(gm_tls_all)); \
    gm_tls_p; }))
#define gm_bt_top GM_TLS_AT(gm_bt *, "gm_bt_top")
#define gm_unw GM_TLS_AT(gm_unwind, "gm_unw")
#define gm_cur_fiber GM_TLS_AT(gm_fiber *, "gm_cur_fiber")
#define gm_stack_limit GM_TLS_AT(uintptr_t, "gm_stack_limit")
#define gm_safe_stack_top GM_TLS_AT(gm_safe_frame_cap *, "gm_safe_stack_top")
#define gm_safe_me GM_TLS_AT(gm_safe_thread, "gm_safe_me")
#else
#define GM_TLS_VAR(type, name) GM_TLS type name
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
GM_API_VAR GM_TLS_VAR(gm_bt *, gm_bt_top);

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
GM_API_VAR GM_TLS_VAR(gm_safe_frame_cap *, gm_safe_stack_top);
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
GM_API_VAR GM_TLS_VAR(gm_safe_thread, gm_safe_me);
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

/* ---- checksums (behind std/hash) -------------------------------------------------------- */

/* The CRC-32 state `crc` after the n bytes at p (n >= 64, a multiple of 16), or -1 if the
 * processor has no instructions for it. */
GM_API int64_t gm_crc32_blocks(uint32_t crc, const uint8_t *p, size_t n);
/* Mixes the n bytes at p (a multiple of 64) into the SHA-256 state of `len` (32) bytes at
 * `state`: 0, or -1 if the processor has no instructions for it. */
GM_API int64_t gm_sha256_blocks(uint8_t *state, size_t len, const uint8_t *p, size_t n);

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
GM_API_VAR GM_TLS_VAR(gm_unwind, gm_unw);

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
GM_API_VAR GM_TLS_VAR(gm_fiber *, gm_cur_fiber);   /* the running fiber, or NULL on the thread's stack */
GM_API_VAR GM_TLS_VAR(uintptr_t, gm_stack_limit);        /* of the running stack; 0 if unknown */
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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c695aum3fk1_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c6mgd0fj5ak_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[8]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[8]; const void *f52; uint8_t f53[8]; const void *f54; uint8_t f55[8]; const void *f56; uint8_t f57[8]; const void *f58; uint8_t f59[8]; const void *f60; uint8_t f61[8]; const void *f62; uint8_t f63[8]; const void *f64; uint8_t f65[8]; const void *f66; uint8_t f67[8]; const void *f68; uint8_t f69[8]; const void *f70; uint8_t f71[8]; const void *f72; uint8_t f73[8]; const void *f74; uint8_t f75[8]; const void *f76; uint8_t f77[8]; const void *f78; uint8_t f79[8]; const void *f80; uint8_t f81[8]; const void *f82; uint8_t f83[8]; const void *f84; uint8_t f85[8]; const void *f86; uint8_t f87[8]; const void *f88; uint8_t f89[8]; const void *f90; uint8_t f91[8]; const void *f92; uint8_t f93[8]; const void *f94; uint8_t f95[8]; const void *f96; uint8_t f97[8]; const void *f98; uint8_t f99[8]; const void *f100; uint8_t f101[8]; const void *f102; uint8_t f103[8]; const void *f104; uint8_t f105[8]; const void *f106; uint8_t f107[8]; const void *f108; uint8_t f109[8]; const void *f110; uint8_t f111[8]; const void *f112; uint8_t f113[8]; const void *f114; uint8_t f115[8]; const void *f116; uint8_t f117[8]; const void *f118; uint8_t f119[8]; const void *f120; uint8_t f121[8]; const void *f122; uint8_t f123[8]; const void *f124; uint8_t f125[8]; const void *f126; uint8_t f127[8]; const void *f128; uint8_t f129[8]; const void *f130; uint8_t f131[8]; const void *f132; uint8_t f133[8]; const void *f134; uint8_t f135[8]; const void *f136; uint8_t f137[8]; const void *f138; uint8_t f139[8]; const void *f140; uint8_t f141[8]; const void *f142; uint8_t f143[8]; const void *f144; uint8_t f145[8]; const void *f146; uint8_t f147[8]; const void *f148; uint8_t f149[8]; const void *f150; uint8_t f151[8]; const void *f152; uint8_t f153[8]; const void *f154; uint8_t f155[8]; const void *f156; uint8_t f157[8]; const void *f158; uint8_t f159[8]; const void *f160; uint8_t f161[8]; const void *f162; uint8_t f163[8]; const void *f164; uint8_t f165[8]; const void *f166; uint8_t f167[8]; const void *f168; uint8_t f169[8]; const void *f170; uint8_t f171[8]; const void *f172; uint8_t f173[8]; const void *f174; uint8_t f175[8]; const void *f176; uint8_t f177[8]; const void *f178; uint8_t f179[8]; const void *f180; uint8_t f181[8]; const void *f182; uint8_t f183[8]; const void *f184; uint8_t f185[8]; const void *f186; uint8_t f187[8]; const void *f188; uint8_t f189[8]; const void *f190; uint8_t f191[8]; const void *f192; uint8_t f193[8]; const void *f194; uint8_t f195[8]; const void *f196; uint8_t f197[8]; const void *f198; uint8_t f199[8]; const void *f200; uint8_t f201[8]; const void *f202; uint8_t f203[8]; const void *f204; uint8_t f205[8]; const void *f206; uint8_t f207[8]; const void *f208; uint8_t f209[8]; const void *f210; uint8_t f211[8]; const void *f212; uint8_t f213[8]; const void *f214; uint8_t f215[8]; const void *f216; uint8_t f217[8]; const void *f218; uint8_t f219[8]; const void *f220; uint8_t f221[8]; const void *f222; uint8_t f223[8]; const void *f224; uint8_t f225[8]; const void *f226; uint8_t f227[8]; const void *f228; uint8_t f229[8]; const void *f230; uint8_t f231[8]; const void *f232; uint8_t f233[8]; const void *f234; uint8_t f235[8]; const void *f236; uint8_t f237[8]; const void *f238; uint8_t f239[8]; const void *f240; uint8_t f241[8]; const void *f242; uint8_t f243[8]; const void *f244; uint8_t f245[8]; const void *f246; uint8_t f247[8]; const void *f248; uint8_t f249[8]; const void *f250; uint8_t f251[8]; const void *f252; uint8_t f253[8]; const void *f254; uint8_t f255[8]; const void *f256; uint8_t f257[8]; const void *f258; uint8_t f259[8]; const void *f260; uint8_t f261[8]; const void *f262; uint8_t f263[8]; const void *f264; uint8_t f265[8]; const void *f266; uint8_t f267[8]; const void *f268; uint8_t f269[8]; const void *f270; uint8_t f271[8]; const void *f272; uint8_t f273[8]; const void *f274; uint8_t f275[8]; const void *f276; uint8_t f277[8]; const void *f278; uint8_t f279[8]; const void *f280; uint8_t f281[8]; const void *f282; uint8_t f283[8]; } gm_cbhscreer1c_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cftc9ncjfm7_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[8]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[8]; } gm_ciauh9u3dso_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cirof5sg15a_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cjr3tjj87ef_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cl074tnvacc_t;
typedef struct { uint8_t f0[8]; const void *f1; uint8_t f2[16]; const void *f3; uint8_t f4[8]; const void *f5; uint8_t f6[8]; const void *f7; uint8_t f8[8]; const void *f9; uint8_t f10[8]; const void *f11; uint8_t f12[16]; const void *f13; uint8_t f14[16]; const void *f15; uint8_t f16[16]; const void *f17; uint8_t f18[16]; const void *f19; uint8_t f20[8]; const void *f21; uint8_t f22[8]; const void *f23; uint8_t f24[8]; const void *f25; uint8_t f26[8]; const void *f27; uint8_t f28[16]; const void *f29; uint8_t f30[16]; const void *f31; uint8_t f32[16]; const void *f33; uint8_t f34[16]; const void *f35; uint8_t f36[8]; const void *f37; uint8_t f38[8]; const void *f39; uint8_t f40[8]; const void *f41; uint8_t f42[8]; const void *f43; uint8_t f44[16]; const void *f45; uint8_t f46[16]; const void *f47; uint8_t f48[16]; const void *f49; uint8_t f50[16]; const void *f51; uint8_t f52[8]; const void *f53; uint8_t f54[8]; const void *f55; uint8_t f56[8]; const void *f57; uint8_t f58[8]; const void *f59; uint8_t f60[16]; const void *f61; uint8_t f62[16]; const void *f63; uint8_t f64[16]; const void *f65; uint8_t f66[16]; const void *f67; uint8_t f68[8]; const void *f69; uint8_t f70[8]; const void *f71; uint8_t f72[8]; const void *f73; uint8_t f74[8]; const void *f75; uint8_t f76[16]; const void *f77; uint8_t f78[16]; const void *f79; uint8_t f80[16]; const void *f81; uint8_t f82[16]; const void *f83; uint8_t f84[8]; const void *f85; uint8_t f86[8]; const void *f87; uint8_t f88[8]; const void *f89; uint8_t f90[8]; const void *f91; uint8_t f92[16]; const void *f93; uint8_t f94[16]; const void *f95; uint8_t f96[16]; const void *f97; uint8_t f98[16]; const void *f99; uint8_t f100[8]; const void *f101; uint8_t f102[8]; const void *f103; uint8_t f104[8]; const void *f105; uint8_t f106[8]; const void *f107; uint8_t f108[16]; const void *f109; uint8_t f110[16]; const void *f111; uint8_t f112[16]; const void *f113; uint8_t f114[16]; const void *f115; uint8_t f116[8]; const void *f117; uint8_t f118[8]; const void *f119; uint8_t f120[8]; const void *f121; uint8_t f122[8]; const void *f123; uint8_t f124[16]; const void *f125; uint8_t f126[16]; const void *f127; uint8_t f128[16]; const void *f129; uint8_t f130[16]; const void *f131; uint8_t f132[8]; const void *f133; uint8_t f134[8]; const void *f135; uint8_t f136[8]; const void *f137; uint8_t f138[8]; const void *f139; uint8_t f140[16]; const void *f141; uint8_t f142[16]; const void *f143; uint8_t f144[16]; const void *f145; uint8_t f146[16]; const void *f147; uint8_t f148[8]; const void *f149; uint8_t f150[8]; const void *f151; uint8_t f152[8]; const void *f153; uint8_t f154[8]; const void *f155; uint8_t f156[16]; const void *f157; uint8_t f158[16]; const void *f159; uint8_t f160[16]; const void *f161; uint8_t f162[16]; const void *f163; uint8_t f164[8]; const void *f165; uint8_t f166[8]; const void *f167; uint8_t f168[8]; const void *f169; uint8_t f170[8]; const void *f171; uint8_t f172[16]; const void *f173; uint8_t f174[16]; const void *f175; uint8_t f176[16]; const void *f177; uint8_t f178[16]; const void *f179; uint8_t f180[8]; const void *f181; uint8_t f182[8]; const void *f183; uint8_t f184[8]; const void *f185; uint8_t f186[8]; const void *f187; uint8_t f188[16]; const void *f189; uint8_t f190[16]; const void *f191; uint8_t f192[16]; const void *f193; uint8_t f194[16]; const void *f195; uint8_t f196[8]; const void *f197; uint8_t f198[8]; const void *f199; uint8_t f200[8]; const void *f201; uint8_t f202[8]; const void *f203; uint8_t f204[16]; const void *f205; uint8_t f206[16]; const void *f207; uint8_t f208[16]; const void *f209; uint8_t f210[16]; const void *f211; uint8_t f212[8]; const void *f213; uint8_t f214[8]; const void *f215; uint8_t f216[8]; const void *f217; uint8_t f218[8]; const void *f219; uint8_t f220[16]; const void *f221; uint8_t f222[16]; const void *f223; uint8_t f224[16]; const void *f225; uint8_t f226[16]; const void *f227; uint8_t f228[8]; const void *f229; uint8_t f230[8]; const void *f231; uint8_t f232[8]; const void *f233; uint8_t f234[8]; const void *f235; uint8_t f236[16]; const void *f237; uint8_t f238[16]; const void *f239; uint8_t f240[16]; const void *f241; uint8_t f242[16]; const void *f243; uint8_t f244[8]; const void *f245; uint8_t f246[8]; const void *f247; uint8_t f248[8]; const void *f249; uint8_t f250[8]; const void *f251; uint8_t f252[16]; const void *f253; uint8_t f254[16]; const void *f255; uint8_t f256[16]; const void *f257; uint8_t f258[16]; const void *f259; uint8_t f260[8]; const void *f261; uint8_t f262[8]; const void *f263; uint8_t f264[8]; const void *f265; uint8_t f266[8]; const void *f267; uint8_t f268[16]; const void *f269; uint8_t f270[16]; const void *f271; uint8_t f272[16]; const void *f273; uint8_t f274[16]; const void *f275; uint8_t f276[8]; const void *f277; uint8_t f278[8]; const void *f279; uint8_t f280[8]; const void *f281; uint8_t f282[8]; const void *f283; uint8_t f284[16]; const void *f285; uint8_t f286[16]; const void *f287; uint8_t f288[16]; const void *f289; uint8_t f290[16]; const void *f291; uint8_t f292[8]; const void *f293; uint8_t f294[8]; const void *f295; uint8_t f296[8]; const void *f297; uint8_t f298[8]; const void *f299; uint8_t f300[16]; const void *f301; uint8_t f302[16]; const void *f303; uint8_t f304[16]; const void *f305; uint8_t f306[16]; const void *f307; uint8_t f308[8]; const void *f309; uint8_t f310[8]; const void *f311; uint8_t f312[8]; const void *f313; uint8_t f314[8]; const void *f315; uint8_t f316[16]; const void *f317; uint8_t f318[16]; const void *f319; uint8_t f320[16]; const void *f321; uint8_t f322[16]; const void *f323; uint8_t f324[8]; const void *f325; uint8_t f326[8]; const void *f327; uint8_t f328[8]; const void *f329; uint8_t f330[8]; const void *f331; uint8_t f332[16]; const void *f333; uint8_t f334[16]; const void *f335; uint8_t f336[16]; const void *f337; uint8_t f338[16]; const void *f339; uint8_t f340[8]; const void *f341; uint8_t f342[8]; const void *f343; uint8_t f344[8]; const void *f345; uint8_t f346[8]; const void *f347; uint8_t f348[16]; const void *f349; uint8_t f350[16]; const void *f351; uint8_t f352[16]; const void *f353; uint8_t f354[16]; const void *f355; uint8_t f356[8]; const void *f357; uint8_t f358[8]; const void *f359; uint8_t f360[8]; const void *f361; uint8_t f362[8]; const void *f363; uint8_t f364[16]; const void *f365; uint8_t f366[16]; const void *f367; uint8_t f368[16]; const void *f369; uint8_t f370[16]; const void *f371; uint8_t f372[8]; const void *f373; uint8_t f374[8]; const void *f375; uint8_t f376[8]; const void *f377; uint8_t f378[8]; const void *f379; uint8_t f380[16]; const void *f381; uint8_t f382[16]; const void *f383; uint8_t f384[16]; const void *f385; uint8_t f386[16]; const void *f387; uint8_t f388[8]; const void *f389; uint8_t f390[8]; const void *f391; uint8_t f392[8]; const void *f393; uint8_t f394[8]; const void *f395; uint8_t f396[16]; const void *f397; uint8_t f398[16]; const void *f399; uint8_t f400[16]; const void *f401; uint8_t f402[16]; const void *f403; uint8_t f404[8]; const void *f405; uint8_t f406[8]; const void *f407; uint8_t f408[8]; const void *f409; uint8_t f410[8]; const void *f411; uint8_t f412[16]; const void *f413; uint8_t f414[16]; const void *f415; uint8_t f416[16]; const void *f417; uint8_t f418[16]; const void *f419; uint8_t f420[8]; const void *f421; uint8_t f422[8]; const void *f423; uint8_t f424[8]; const void *f425; uint8_t f426[8]; const void *f427; uint8_t f428[16]; const void *f429; uint8_t f430[16]; const void *f431; uint8_t f432[16]; const void *f433; uint8_t f434[16]; const void *f435; uint8_t f436[8]; const void *f437; uint8_t f438[8]; const void *f439; uint8_t f440[8]; const void *f441; uint8_t f442[8]; const void *f443; uint8_t f444[16]; const void *f445; uint8_t f446[16]; const void *f447; uint8_t f448[8]; } gm_copjro032f6_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[16]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[16]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[16]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[16]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[16]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[16]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[16]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[16]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[16]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[16]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[16]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[16]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[16]; const void *f52; uint8_t f53[8]; const void *f54; uint8_t f55[16]; const void *f56; uint8_t f57[8]; const void *f58; uint8_t f59[16]; const void *f60; uint8_t f61[8]; const void *f62; uint8_t f63[16]; const void *f64; uint8_t f65[8]; const void *f66; uint8_t f67[16]; const void *f68; uint8_t f69[8]; const void *f70; uint8_t f71[16]; const void *f72; uint8_t f73[8]; const void *f74; uint8_t f75[16]; const void *f76; uint8_t f77[8]; const void *f78; uint8_t f79[16]; const void *f80; uint8_t f81[8]; const void *f82; uint8_t f83[16]; const void *f84; uint8_t f85[8]; const void *f86; uint8_t f87[16]; const void *f88; uint8_t f89[8]; const void *f90; uint8_t f91[16]; const void *f92; uint8_t f93[8]; const void *f94; uint8_t f95[16]; const void *f96; uint8_t f97[8]; const void *f98; uint8_t f99[16]; const void *f100; uint8_t f101[8]; const void *f102; uint8_t f103[16]; const void *f104; uint8_t f105[8]; const void *f106; uint8_t f107[16]; const void *f108; uint8_t f109[8]; const void *f110; uint8_t f111[16]; const void *f112; uint8_t f113[8]; const void *f114; uint8_t f115[16]; const void *f116; uint8_t f117[8]; const void *f118; uint8_t f119[16]; const void *f120; uint8_t f121[8]; const void *f122; uint8_t f123[16]; const void *f124; uint8_t f125[8]; const void *f126; uint8_t f127[16]; const void *f128; uint8_t f129[8]; const void *f130; uint8_t f131[16]; } gm_cp03kna2pg5_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cv98ob7u5a4_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3o95q08cbk_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4i0jaijeuh_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4iff2n4q2q_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k78o1gv2aea_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8373ms9f8l_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ka997j1pdm7_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kbfa5mqttdv_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kboeaci7u3r_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kbsqalkcupf_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kceetpd3g85_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdvrlsu40v3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ke1o9nchpfo_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kibr35ilp54_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjfj7vb8sn3_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kksbkr085jq_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kl1t9usf1va_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kmnalubd2lf_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_knjegli7s8j_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kojtndgobcj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kolj4fg0u25_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kppf7rmfvgk_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kqc13m8a50q_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kvi5lob0ltm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kvp9m9fg1c2_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; int64_t f1; gm_b16_8 f2; } gm_tqj9esv5ukti3;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { gm_b16_8 f0; gm_tqj9esv5ukti3 f1; } gm_tggvvh3lncvcg;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tqj9esv5ukti3) == 40 && _Alignof(gm_tqj9esv5ukti3) == 8 && offsetof(gm_tqj9esv5ukti3, f0) == 0 && offsetof(gm_tqj9esv5ukti3, f1) == 16 && offsetof(gm_tqj9esv5ukti3, f2) == 24, "layout of `Doc`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tggvvh3lncvcg) == 56 && _Alignof(gm_tggvvh3lncvcg) == 8 && offsetof(gm_tggvvh3lncvcg, f0) == 0 && offsetof(gm_tggvvh3lncvcg, f1) == 16, "layout of `Slot(string, Doc)`");
struct gm_fr_args_6h3q549 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_oq9aajs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_exit_3f2ui1h {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_pu4l0vm {
    gm_frame h;
    gm_tggvvh3lncvcg l0; /* <item> */
    gm_tggvvh3lncvcg l1; /* kv */
    gm_b0_1 ret;
};
struct gm_fr_for_body_u826c5m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_overlays_6rdbiin {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_trqfvmjtt4sij ret;
    gm_b0_1 w0;
};
struct gm_fr_push_302k12h {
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
struct gm_fr_regrow_5c6uc3s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_terms_gfuh3dq {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* words */
    gm_trqfvmjtt4sij l3; /* content */
    gm_trqfvmjtt4sij l8; /* out */
    gm_b16_8 l12; /* w */
    gm_trqfvmjtt4sij l13; /* alts */
    uint8_t l17; /* in_group */
    gm_trqfvmjtt4sij ret;
    gm_b0_1 w0;
    gm_b0_1 w4;
    gm_b0_1 w5;
};
struct gm_fr_var_vamklqg {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
inline __attribute__((aligned(4))) gm_b16_8 gm_f_args_6h3q549(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_oq9aajs(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exit_3f2ui1h(void *env, gm_node *cx, gm_node *inst, uint8_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_6unss51(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_je36lnm(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_jla4pqb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_mjh4l2m(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_pu4l0vm(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_thg9d1v(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_u826c5m(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_u826c5m_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_ul435is(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_lowered_hjd29r4(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_lowered_hjd29r4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_302k12h(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5c6uc3s(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) void gm_f_var_vamklqg(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern const uint8_t gm_c01fm5fgf4g[13] __attribute__((aligned(1)));
extern const uint8_t gm_c02l533ecga[14] __attribute__((aligned(1)));
extern const uint8_t gm_c099vnnrl4k[25] __attribute__((aligned(1)));
extern const uint8_t gm_c0a12hgb92j[36] __attribute__((aligned(1)));
extern const uint8_t gm_c0cvg403c0s[6] __attribute__((aligned(1)));
extern const uint8_t gm_c0emjeitj17[3] __attribute__((aligned(1)));
extern const uint8_t gm_c0fmsmsmlcj[6] __attribute__((aligned(1)));
extern const uint8_t gm_c0nmflsjn73[33] __attribute__((aligned(1)));
extern const uint8_t gm_c0nv99qabho[7] __attribute__((aligned(1)));
extern const uint8_t gm_c0o0tugka60[7] __attribute__((aligned(1)));
extern const uint8_t gm_c0oqdmqdutt[9] __attribute__((aligned(1)));
extern const uint8_t gm_c0ug5g365mp[12] __attribute__((aligned(1)));
extern const uint8_t gm_c10ffsrgt1k[5] __attribute__((aligned(1)));
extern const uint8_t gm_c15t4vjjvd3[9] __attribute__((aligned(1)));
extern const uint8_t gm_c16k3bd560r[7] __attribute__((aligned(1)));
extern const uint8_t gm_c17dijich2j[83] __attribute__((aligned(1)));
extern const uint8_t gm_c1agavde478[5] __attribute__((aligned(1)));
extern const uint8_t gm_c1as3kor3pa[13] __attribute__((aligned(1)));
extern const uint8_t gm_c1baacolpvn[22] __attribute__((aligned(1)));
extern const uint8_t gm_c1gs1htr6f5[30] __attribute__((aligned(1)));
extern const uint8_t gm_c1i8nujdgu3[48] __attribute__((aligned(1)));
extern const uint8_t gm_c1keu5gcn1a[7] __attribute__((aligned(1)));
extern const uint8_t gm_c1kkeq6f7mq[7] __attribute__((aligned(1)));
extern const uint8_t gm_c1porvbiqi6[195] __attribute__((aligned(1)));
extern const uint8_t gm_c1rlmsn234s[7] __attribute__((aligned(1)));
extern const uint8_t gm_c237aavqtuh[97] __attribute__((aligned(1)));
extern const uint8_t gm_c264f0qs8io[11] __attribute__((aligned(1)));
extern const uint8_t gm_c2hj25jp1q8[5] __attribute__((aligned(1)));
extern const uint8_t gm_c2jik3onaam[7] __attribute__((aligned(1)));
extern const uint8_t gm_c2lmta39ibd[5] __attribute__((aligned(1)));
extern const uint8_t gm_c2n30o6p5rm[4] __attribute__((aligned(1)));
extern const uint8_t gm_c2qasjcr5qo[6] __attribute__((aligned(1)));
extern const uint8_t gm_c30av4qfbt9[23] __attribute__((aligned(1)));
extern const uint8_t gm_c30vu5r76dh[18] __attribute__((aligned(1)));
extern const uint8_t gm_c31001stuup[13] __attribute__((aligned(1)));
extern const uint8_t gm_c310m7rgmqq[51] __attribute__((aligned(1)));
extern const uint8_t gm_c33qal441g5[15] __attribute__((aligned(1)));
extern const uint8_t gm_c38t245tvct[4] __attribute__((aligned(1)));
extern const uint8_t gm_c3b66huh167[150] __attribute__((aligned(1)));
extern const uint8_t gm_c3d8jcfsnkq[70] __attribute__((aligned(1)));
extern const uint8_t gm_c3dvm7tt4f4[73] __attribute__((aligned(1)));
extern const uint8_t gm_c3ki7bqn6sb[21] __attribute__((aligned(1)));
extern const uint8_t gm_c3kqdkhhg3s[6] __attribute__((aligned(1)));
extern const uint8_t gm_c3m502r9e16[5] __attribute__((aligned(1)));
extern const uint8_t gm_c3t9j4os74u[13] __attribute__((aligned(1)));
extern const uint8_t gm_c3v935br7l4[39] __attribute__((aligned(1)));
extern const uint8_t gm_c418sdr24t7[4] __attribute__((aligned(1)));
extern const uint8_t gm_c4d8od8j2iq[18] __attribute__((aligned(1)));
extern const uint8_t gm_c4eiqep2n0u[9] __attribute__((aligned(1)));
extern const uint8_t gm_c4f7v5er3vm[16] __attribute__((aligned(1)));
extern const uint8_t gm_c4kkib26ggi[4] __attribute__((aligned(1)));
extern const uint8_t gm_c4lg3tqgson[10] __attribute__((aligned(1)));
extern const uint8_t gm_c4nirk94p0t[6] __attribute__((aligned(1)));
extern const uint8_t gm_c4sc0lubfqj[10] __attribute__((aligned(1)));
extern const uint8_t gm_c4snvpbutlj[1] __attribute__((aligned(1)));
extern const uint8_t gm_c4tvf8kfd7m[16] __attribute__((aligned(1)));
extern const uint8_t gm_c4uoo6ehkoh[15] __attribute__((aligned(1)));
extern const uint8_t gm_c504sq5i0he[9] __attribute__((aligned(1)));
extern const uint8_t gm_c52vg2uusgn[14] __attribute__((aligned(1)));
extern const uint8_t gm_c570bgj31s2[2] __attribute__((aligned(1)));
extern const uint8_t gm_c583a6noc86[4] __attribute__((aligned(1)));
extern const uint8_t gm_c58ne7ui4pa[13] __attribute__((aligned(1)));
extern const uint8_t gm_c59g5te78bs[8] __attribute__((aligned(1)));
extern const uint8_t gm_c59qnp0q4ms[63] __attribute__((aligned(1)));
extern const uint8_t gm_c5bj8e9l5cd[23] __attribute__((aligned(1)));
extern const uint8_t gm_c5c1k4hoivo[20] __attribute__((aligned(1)));
extern const uint8_t gm_c5hfgidm9np[1] __attribute__((aligned(1)));
extern const uint8_t gm_c5hur80rrks[15] __attribute__((aligned(1)));
extern const uint8_t gm_c5j2v3315hp[4] __attribute__((aligned(1)));
extern const uint8_t gm_c5kurbprf62[22] __attribute__((aligned(1)));
extern const uint8_t gm_c5ne1qdi7p7[11] __attribute__((aligned(1)));
extern const uint8_t gm_c5tjalq562j[23] __attribute__((aligned(1)));
extern const uint8_t gm_c5uhedea9io[39] __attribute__((aligned(1)));
extern const uint8_t gm_c5v8no5fc62[2] __attribute__((aligned(1)));
extern const uint8_t gm_c5vp9usq9ge[1] __attribute__((aligned(1)));
extern const uint8_t gm_c61qv5675vc[2] __attribute__((aligned(1)));
extern const uint8_t gm_c628uli3k3p[12] __attribute__((aligned(4)));
extern const uint8_t gm_c64lma3f0q6[12] __attribute__((aligned(1)));
extern const uint8_t gm_c64s6sb4sn9[4] __attribute__((aligned(1)));
extern const uint8_t gm_c66232j4h9h[8] __attribute__((aligned(1)));
extern const uint8_t gm_c69544ter0k[15] __attribute__((aligned(1)));
extern const gm_c695aum3fk1_t gm_c695aum3fk1[1] __attribute__((aligned(8)));
extern const uint8_t gm_c6ej0m90bf0[5] __attribute__((aligned(1)));
extern const uint8_t gm_c6fvrdk2b0n[22] __attribute__((aligned(1)));
extern const uint8_t gm_c6glt8b6rqa[5] __attribute__((aligned(1)));
extern const uint8_t gm_c6j4khopbdp[82] __attribute__((aligned(1)));
extern const uint8_t gm_c6j8kar54p4[2] __attribute__((aligned(1)));
extern const uint8_t gm_c6k5gehn8jo[13] __attribute__((aligned(1)));
extern const uint8_t gm_c6kn01arktm[3] __attribute__((aligned(1)));
extern const gm_c6mgd0fj5ak_t gm_c6mgd0fj5ak[1] __attribute__((aligned(8)));
extern const uint8_t gm_c6o9ruov6h5[8] __attribute__((aligned(1)));
extern const uint8_t gm_c6q5kcgglgv[31] __attribute__((aligned(1)));
extern const uint8_t gm_c6s0f6lbp98[6] __attribute__((aligned(1)));
extern const uint8_t gm_c6t0rh38ll2[15] __attribute__((aligned(1)));
extern const uint8_t gm_c6u38ef4rdp[15] __attribute__((aligned(1)));
extern const uint8_t gm_c6u4h3srhov[31] __attribute__((aligned(1)));
extern const uint8_t gm_c6u85efse84[11] __attribute__((aligned(1)));
extern const uint8_t gm_c6vq3ug1mv3[16] __attribute__((aligned(1)));
extern const uint8_t gm_c70jcg669ii[44] __attribute__((aligned(1)));
extern const uint8_t gm_c70orojok3s[11] __attribute__((aligned(1)));
extern const uint8_t gm_c76orec6ach[12] __attribute__((aligned(1)));
extern const uint8_t gm_c78abmca03o[13] __attribute__((aligned(1)));
extern const uint8_t gm_c78e6kk236b[6] __attribute__((aligned(1)));
extern const uint8_t gm_c79qa1s1lpv[1] __attribute__((aligned(1)));
extern const uint8_t gm_c7dp33o2jfc[6] __attribute__((aligned(1)));
extern const uint8_t gm_c7fvsbve1eh[18] __attribute__((aligned(1)));
extern const uint8_t gm_c7jikq4ggbu[8] __attribute__((aligned(1)));
extern const uint8_t gm_c7p4meqi7ks[41] __attribute__((aligned(1)));
extern const uint8_t gm_c7q4pcbii9j[9] __attribute__((aligned(1)));
extern const uint8_t gm_c7sdi0gm4a8[11] __attribute__((aligned(1)));
extern const uint8_t gm_c7vjsvuchav[4] __attribute__((aligned(1)));
extern const uint8_t gm_c816s01fg7o[9] __attribute__((aligned(1)));
extern const uint8_t gm_c81sn2k9g0l[6] __attribute__((aligned(1)));
extern const uint8_t gm_c81vs5k18h7[10] __attribute__((aligned(1)));
extern const uint8_t gm_c826abq392m[13] __attribute__((aligned(1)));
extern const uint8_t gm_c82vphsr7gl[39] __attribute__((aligned(1)));
extern const uint8_t gm_c86g9nqugnt[13] __attribute__((aligned(1)));
extern const uint8_t gm_c86qumbhp05[41] __attribute__((aligned(1)));
extern const uint8_t gm_c88ce8ib2d1[14] __attribute__((aligned(1)));
extern const uint8_t gm_c88tia8v7a9[8] __attribute__((aligned(1)));
extern const uint8_t gm_c8anr3qu9ks[42] __attribute__((aligned(1)));
extern const uint8_t gm_c8bsr7cgh3j[18] __attribute__((aligned(1)));
extern const uint8_t gm_c8dpqdvd50s[4] __attribute__((aligned(1)));
extern const uint8_t gm_c8ga70gtg9s[5] __attribute__((aligned(1)));
extern const uint8_t gm_c8hkb2fvbs3[12] __attribute__((aligned(1)));
extern const uint8_t gm_c8l59o1q5i1[5] __attribute__((aligned(1)));
extern const uint8_t gm_c8m179fh023[7] __attribute__((aligned(1)));
extern const uint8_t gm_c8mpht5ip9j[4] __attribute__((aligned(1)));
extern const uint8_t gm_c8oatsru1jm[2] __attribute__((aligned(1)));
extern const uint8_t gm_c8pjqouuqsv[13] __attribute__((aligned(1)));
extern const uint8_t gm_c903qc3thu8[19] __attribute__((aligned(1)));
extern const uint8_t gm_c915b92mhbu[17] __attribute__((aligned(1)));
extern const uint8_t gm_c9325bg5d5n[20] __attribute__((aligned(1)));
extern const uint8_t gm_c94f79219o3[15] __attribute__((aligned(1)));
extern const uint8_t gm_c98lb46hl68[14] __attribute__((aligned(1)));
extern const uint8_t gm_c98mgr654o2[10] __attribute__((aligned(1)));
extern const uint8_t gm_c9ae5jeh9nj[38] __attribute__((aligned(1)));
extern const uint8_t gm_c9cch2tm6i7[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9cmqrb5nuj[10] __attribute__((aligned(1)));
extern const uint8_t gm_c9dl546kbus[29] __attribute__((aligned(1)));
extern const uint8_t gm_c9jc18grrgf[6] __attribute__((aligned(1)));
extern const uint8_t gm_c9pbb4tt1vv[4] __attribute__((aligned(1)));
extern const uint8_t gm_c9rethb3j04[8] __attribute__((aligned(1)));
extern const uint8_t gm_c9tbf5kn6tl[9] __attribute__((aligned(1)));
extern const uint8_t gm_ca00lbkq8a6[39] __attribute__((aligned(1)));
extern const uint8_t gm_ca1i0k08hoj[9] __attribute__((aligned(1)));
extern const uint8_t gm_ca4b14njec4[59] __attribute__((aligned(1)));
extern const uint8_t gm_ca72kkkhsd1[61] __attribute__((aligned(1)));
extern const uint8_t gm_ca8mmmmm2cq[98] __attribute__((aligned(1)));
extern const uint8_t gm_cactna7apch[35] __attribute__((aligned(1)));
extern const uint8_t gm_cae0i96m55s[79] __attribute__((aligned(1)));
extern const uint8_t gm_cafpa6v60hj[10] __attribute__((aligned(1)));
extern const uint8_t gm_cajeglacjl3[18] __attribute__((aligned(1)));
extern const uint8_t gm_cao5fef24ve[101] __attribute__((aligned(1)));
extern const uint8_t gm_cap2pevs5d7[10] __attribute__((aligned(1)));
extern const uint8_t gm_car5irddvg4[16] __attribute__((aligned(1)));
extern const uint8_t gm_car61cv9dbf[4] __attribute__((aligned(1)));
extern const uint8_t gm_cau2atnd303[15] __attribute__((aligned(1)));
extern const uint8_t gm_cb03c1ad5oh[1] __attribute__((aligned(1)));
extern const uint8_t gm_cb2j9mv5q4d[19] __attribute__((aligned(1)));
extern const uint8_t gm_cb3qhlsrklq[6] __attribute__((aligned(1)));
extern const uint8_t gm_cb42o9tqcp2[102] __attribute__((aligned(1)));
extern const uint8_t gm_cb99br80fsc[82] __attribute__((aligned(1)));
extern const uint8_t gm_cbd29a4ru9k[11] __attribute__((aligned(1)));
extern const uint8_t gm_cbdr4br0jt6[1] __attribute__((aligned(1)));
extern const uint8_t gm_cbhpedmuvm2[12] __attribute__((aligned(1)));
extern const gm_cbhscreer1c_t gm_cbhscreer1c[1] __attribute__((aligned(8)));
extern const uint8_t gm_cbir49ice2h[18] __attribute__((aligned(1)));
extern const uint8_t gm_cbjh9sk1tcb[175] __attribute__((aligned(1)));
extern const uint8_t gm_cbsebiq1p67[5] __attribute__((aligned(1)));
extern const uint8_t gm_cbshkufuroq[6] __attribute__((aligned(1)));
extern const uint8_t gm_cbu17hrrfed[2] __attribute__((aligned(1)));
extern const uint8_t gm_cc2ev8qmage[10] __attribute__((aligned(1)));
extern const uint8_t gm_cc2uavlfe5j[14] __attribute__((aligned(1)));
extern const uint8_t gm_cc3u1rvem4m[4] __attribute__((aligned(1)));
extern const uint8_t gm_cc97bb7n3qm[45] __attribute__((aligned(1)));
extern const uint8_t gm_ccab6khnhmn[51] __attribute__((aligned(1)));
extern const uint8_t gm_ccceq61ke3a[3] __attribute__((aligned(1)));
extern const uint8_t gm_ccdput8egkq[1] __attribute__((aligned(1)));
extern const uint8_t gm_ccdrkf6s38f[12] __attribute__((aligned(1)));
extern const uint8_t gm_ccju38ilqnu[6] __attribute__((aligned(1)));
extern const uint8_t gm_cckkk9i604p[11] __attribute__((aligned(1)));
extern const uint8_t gm_ccq1ic72nb2[14] __attribute__((aligned(1)));
extern const uint8_t gm_ccr8bgokjsb[4] __attribute__((aligned(1)));
extern const uint8_t gm_ccs2od9vgvc[92] __attribute__((aligned(1)));
extern const uint8_t gm_cct8971io60[4] __attribute__((aligned(1)));
extern const uint8_t gm_cctsm2s87el[10] __attribute__((aligned(1)));
extern const uint8_t gm_ccv8r51in2p[3] __attribute__((aligned(1)));
extern const uint8_t gm_ccvd6nn89vj[7] __attribute__((aligned(1)));
extern const uint8_t gm_cd30bp52p78[11] __attribute__((aligned(1)));
extern const uint8_t gm_cd4f93fbuq6[2] __attribute__((aligned(1)));
extern const uint8_t gm_cd7v519ep5g[29] __attribute__((aligned(1)));
extern const uint8_t gm_cda87ofb37h[15] __attribute__((aligned(1)));
extern const uint8_t gm_cddo5hhe5nr[18] __attribute__((aligned(1)));
extern const uint8_t gm_cdg6iib59cd[2] __attribute__((aligned(1)));
extern const uint8_t gm_cdh5qiilgrn[13] __attribute__((aligned(1)));
extern const uint8_t gm_cdos8jtiikf[13] __attribute__((aligned(1)));
extern const uint8_t gm_cdqdtfshgd4[18] __attribute__((aligned(1)));
extern const uint8_t gm_cdvttr1pvnr[15] __attribute__((aligned(1)));
extern const uint8_t gm_ce15qpuur9d[36] __attribute__((aligned(1)));
extern const uint8_t gm_ce18s89m2u2[35] __attribute__((aligned(1)));
extern const uint8_t gm_ce2b5on0vjg[15] __attribute__((aligned(1)));
extern const uint8_t gm_ce539v4ug9j[16] __attribute__((aligned(1)));
extern const uint8_t gm_ce9dcaj09r1[65] __attribute__((aligned(1)));
extern const uint8_t gm_cebrh712ku4[9] __attribute__((aligned(1)));
extern const uint8_t gm_ceclao5kgu9[14] __attribute__((aligned(1)));
extern const uint8_t gm_cedq6b4ttpp[11] __attribute__((aligned(1)));
extern const uint8_t gm_cee7d410l6g[12] __attribute__((aligned(1)));
extern const uint8_t gm_ceeb6g1h1gk[12] __attribute__((aligned(1)));
extern const uint8_t gm_cejrd7nu75t[67] __attribute__((aligned(1)));
extern const uint8_t gm_ceo50ect6mt[5] __attribute__((aligned(1)));
extern const uint8_t gm_ceu6v9om2dk[15] __attribute__((aligned(1)));
extern const uint8_t gm_cf029ssb0mp[14] __attribute__((aligned(1)));
extern const uint8_t gm_cf6ql0kffhg[8] __attribute__((aligned(1)));
extern const uint8_t gm_cf77agrbbv5[15] __attribute__((aligned(1)));
extern const uint8_t gm_cfbqhb7pt05[69] __attribute__((aligned(1)));
extern const uint8_t gm_cfegv7iipka[14] __attribute__((aligned(1)));
extern const uint8_t gm_cfi8o27oni0[3] __attribute__((aligned(1)));
extern const uint8_t gm_cfn3nbhmpco[45] __attribute__((aligned(1)));
extern const uint8_t gm_cfplnhppn86[4] __attribute__((aligned(1)));
extern const uint8_t gm_cfrlu86gp47[6] __attribute__((aligned(1)));
extern const uint8_t gm_cfrpq8kj96t[17] __attribute__((aligned(1)));
extern const gm_cftc9ncjfm7_t gm_cftc9ncjfm7[1] __attribute__((aligned(8)));
extern const uint8_t gm_cfttcejpcms[16] __attribute__((aligned(1)));
extern const uint8_t gm_cfuj2llrtlq[9] __attribute__((aligned(1)));
extern const uint8_t gm_cfvcca8ruj1[6] __attribute__((aligned(1)));
extern const uint8_t gm_cg10piafls0[6] __attribute__((aligned(1)));
extern const uint8_t gm_cg6nbhmradv[6] __attribute__((aligned(1)));
extern const uint8_t gm_cg8fuu8b6b5[3] __attribute__((aligned(1)));
extern const uint8_t gm_cg8kccif0rg[13] __attribute__((aligned(1)));
extern const uint8_t gm_cgk2iceckd6[6] __attribute__((aligned(1)));
extern const uint8_t gm_cgm1ahhcek9[4] __attribute__((aligned(1)));
extern const uint8_t gm_cgmp0va57g3[5] __attribute__((aligned(1)));
extern const uint8_t gm_cgq5acta3cn[7] __attribute__((aligned(1)));
extern const uint8_t gm_cgq7ggnu657[4] __attribute__((aligned(1)));
extern const uint8_t gm_cgqf9ts1s3v[14] __attribute__((aligned(1)));
extern const uint8_t gm_cgrsc4flhc5[14] __attribute__((aligned(1)));
extern const uint8_t gm_cgsb4vdp8u1[38] __attribute__((aligned(1)));
extern const uint8_t gm_ch2achv2lgd[11] __attribute__((aligned(1)));
extern const uint8_t gm_ch2k5atbqe3[3] __attribute__((aligned(1)));
extern const uint8_t gm_ch4t1ng8gsj[10] __attribute__((aligned(1)));
extern const uint8_t gm_ch9dlar6a9n[8] __attribute__((aligned(1)));
extern const uint8_t gm_chaen6eif0o[15] __attribute__((aligned(1)));
extern const uint8_t gm_chc3giaorfv[2] __attribute__((aligned(1)));
extern const uint8_t gm_cheo57u0oc5[14] __attribute__((aligned(1)));
extern const uint8_t gm_chifcrrtlq6[12] __attribute__((aligned(1)));
extern const uint8_t gm_chrou4n2h7e[9] __attribute__((aligned(1)));
extern const uint8_t gm_chu76sl03kb[13] __attribute__((aligned(1)));
extern const uint8_t gm_ci23an19u07[5] __attribute__((aligned(1)));
extern const uint8_t gm_ci23qn090f6[17] __attribute__((aligned(1)));
extern const uint8_t gm_ci2402d2hhc[11] __attribute__((aligned(1)));
extern const uint8_t gm_ci4pkcd01ki[3] __attribute__((aligned(1)));
extern const uint8_t gm_ci5lqgheegc[61] __attribute__((aligned(1)));
extern const gm_ciauh9u3dso_t gm_ciauh9u3dso[1] __attribute__((aligned(8)));
extern const uint8_t gm_cidin35pum3[13] __attribute__((aligned(1)));
extern const uint8_t gm_cifoj5336qd[18] __attribute__((aligned(1)));
extern const uint8_t gm_cim1lkek593[7] __attribute__((aligned(1)));
extern const uint8_t gm_ciqrn504k8k[4] __attribute__((aligned(1)));
extern const gm_cirof5sg15a_t gm_cirof5sg15a[1] __attribute__((aligned(8)));
extern const uint8_t gm_ciupo3j0aia[6] __attribute__((aligned(1)));
extern const uint8_t gm_civ2ud9c5po[10] __attribute__((aligned(1)));
extern const uint8_t gm_cj1bcregecg[7] __attribute__((aligned(1)));
extern const uint8_t gm_cj2569turei[6] __attribute__((aligned(1)));
extern const uint8_t gm_cj4ge4vvlni[5] __attribute__((aligned(1)));
extern const uint8_t gm_cj8gnuavshp[12] __attribute__((aligned(1)));
extern const uint8_t gm_cj8mioqg6ek[16] __attribute__((aligned(1)));
extern const uint8_t gm_cjf1ntkldrr[7] __attribute__((aligned(1)));
extern const uint8_t gm_cjgs9qd5v6k[5] __attribute__((aligned(1)));
extern const uint8_t gm_cjhlsbpuja0[6] __attribute__((aligned(1)));
extern const uint8_t gm_cjkj2k9ufbk[6] __attribute__((aligned(1)));
extern const uint8_t gm_cjl4601995t[13] __attribute__((aligned(1)));
extern const uint8_t gm_cjlachn9fir[13] __attribute__((aligned(1)));
extern const uint8_t gm_cjo53irmdpb[71] __attribute__((aligned(1)));
extern const uint8_t gm_cjohcd31avk[90] __attribute__((aligned(1)));
extern const uint8_t gm_cjq42j6t7qk[14] __attribute__((aligned(1)));
extern const uint8_t gm_cjqd5jmi3j0[8] __attribute__((aligned(1)));
extern const gm_cjr3tjj87ef_t gm_cjr3tjj87ef[1] __attribute__((aligned(8)));
extern const uint8_t gm_cjrit27tvl5[10] __attribute__((aligned(1)));
extern const uint8_t gm_cjsfg39fmbq[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjt3l7htolp[13] __attribute__((aligned(1)));
extern const uint8_t gm_cjvnhn00u4t[13] __attribute__((aligned(1)));
extern const uint8_t gm_ck4tba8fb12[87] __attribute__((aligned(1)));
extern const uint8_t gm_ck9pjahg9ap[3] __attribute__((aligned(1)));
extern const uint8_t gm_ckecold1giu[4] __attribute__((aligned(1)));
extern const uint8_t gm_ckglcrlca0g[13] __attribute__((aligned(1)));
extern const uint8_t gm_ckn1choh3ui[25] __attribute__((aligned(1)));
extern const uint8_t gm_ckq6e7hrc93[13] __attribute__((aligned(1)));
extern const uint8_t gm_ckvlel96bm5[35] __attribute__((aligned(1)));
extern const gm_cl074tnvacc_t gm_cl074tnvacc[1] __attribute__((aligned(8)));
extern const uint8_t gm_cl0m1pk2mpb[12] __attribute__((aligned(1)));
extern const uint8_t gm_cl3emhjna2g[14] __attribute__((aligned(1)));
extern const uint8_t gm_cl3ie33v28f[13] __attribute__((aligned(1)));
extern const uint8_t gm_cl5lsi5v3da[26] __attribute__((aligned(1)));
extern const uint8_t gm_clcchfce70r[32] __attribute__((aligned(1)));
extern const uint8_t gm_clcdiaiqroa[36] __attribute__((aligned(1)));
extern const uint8_t gm_clchl8utkfc[13] __attribute__((aligned(1)));
extern const uint8_t gm_clj5j4fe48r[28] __attribute__((aligned(1)));
extern const uint8_t gm_clkgmp93f31[6] __attribute__((aligned(1)));
extern const uint8_t gm_cllju3hn0st[10] __attribute__((aligned(1)));
extern const uint8_t gm_clq0dokb71c[10] __attribute__((aligned(1)));
extern const uint8_t gm_cltj8bcgpf5[13] __attribute__((aligned(1)));
extern const uint8_t gm_clu4fv0pm5k[3] __attribute__((aligned(1)));
extern const uint8_t gm_clui7cdnq31[101] __attribute__((aligned(1)));
extern const uint8_t gm_cm8kbsuigmj[7] __attribute__((aligned(1)));
extern const uint8_t gm_cmbr0qp5t5i[7] __attribute__((aligned(1)));
extern const uint8_t gm_cmcrncrr89v[12] __attribute__((aligned(1)));
extern const uint8_t gm_cmdkb3g3vsh[79] __attribute__((aligned(1)));
extern const uint8_t gm_cmi57r0send[77] __attribute__((aligned(1)));
extern const uint8_t gm_cml0aj2hi94[12] __attribute__((aligned(1)));
extern const uint8_t gm_cmm97l4mbhh[13] __attribute__((aligned(1)));
extern const uint8_t gm_cmmh9mimju5[15] __attribute__((aligned(1)));
extern const uint8_t gm_cmoa94k7or4[20] __attribute__((aligned(1)));
extern const uint8_t gm_cmvbnb4kg1f[8] __attribute__((aligned(1)));
extern const uint8_t gm_cmvsf9hingh[10] __attribute__((aligned(1)));
extern const uint8_t gm_cn2c0dgg5e8[4] __attribute__((aligned(1)));
extern const uint8_t gm_cna5t6g5c6f[7] __attribute__((aligned(1)));
extern const uint8_t gm_cnf15t9ql2r[13] __attribute__((aligned(1)));
extern const uint8_t gm_cnh5e2meqcl[133] __attribute__((aligned(1)));
extern const uint8_t gm_cnhi7dssba7[67] __attribute__((aligned(1)));
extern const uint8_t gm_cnk4ekqee10[7] __attribute__((aligned(1)));
extern const uint8_t gm_cnn8fqhpqqe[6] __attribute__((aligned(1)));
extern const uint8_t gm_cno26of5a7u[8] __attribute__((aligned(1)));
extern const uint8_t gm_cnpg2ooj43q[10] __attribute__((aligned(1)));
extern const uint8_t gm_cnq0djcpaes[4] __attribute__((aligned(1)));
extern const uint8_t gm_cnqset61sji[17] __attribute__((aligned(1)));
extern const uint8_t gm_cnvn9e61625[15] __attribute__((aligned(1)));
extern const uint8_t gm_co01orc0te1[8] __attribute__((aligned(1)));
extern const uint8_t gm_co0amvig9ac[7] __attribute__((aligned(1)));
extern const uint8_t gm_co5512dcj7i[9] __attribute__((aligned(1)));
extern const uint8_t gm_co7hpqta7c0[9] __attribute__((aligned(1)));
extern const uint8_t gm_co7ujjngko6[16] __attribute__((aligned(1)));
extern const uint8_t gm_co83nucbck7[19] __attribute__((aligned(1)));
extern const uint8_t gm_coeib7u2cpa[5] __attribute__((aligned(1)));
extern const uint8_t gm_cohs4vmih44[3] __attribute__((aligned(1)));
extern const uint8_t gm_cokaqjqq180[13] __attribute__((aligned(1)));
extern const uint8_t gm_com4t85th4l[21] __attribute__((aligned(1)));
extern const uint8_t gm_con1v5sm0pd[12] __attribute__((aligned(1)));
extern const gm_copjro032f6_t gm_copjro032f6[1] __attribute__((aligned(8)));
extern const uint8_t gm_cormota6icg[40] __attribute__((aligned(1)));
extern const uint8_t gm_cos1udeokrj[18] __attribute__((aligned(1)));
extern const uint8_t gm_cosm4fn6eve[12] __attribute__((aligned(1)));
extern const uint8_t gm_cotkpas14ei[6] __attribute__((aligned(1)));
extern const uint8_t gm_covf22d3oui[18] __attribute__((aligned(1)));
extern const gm_cp03kna2pg5_t gm_cp03kna2pg5[1] __attribute__((aligned(8)));
extern const uint8_t gm_cpaem8dtcoi[10] __attribute__((aligned(1)));
extern const uint8_t gm_cpaqp63radj[12] __attribute__((aligned(1)));
extern const uint8_t gm_cpbj0me6jah[4] __attribute__((aligned(1)));
extern const uint8_t gm_cpd1659g7v0[25] __attribute__((aligned(1)));
extern const uint8_t gm_cpdomj1c29b[13] __attribute__((aligned(1)));
extern const uint8_t gm_cpfds3vl5qm[11] __attribute__((aligned(1)));
extern const uint8_t gm_cpg09psakre[21] __attribute__((aligned(1)));
extern const uint8_t gm_cpmmcnjkqj3[4] __attribute__((aligned(1)));
extern const uint8_t gm_cppl2vlging[5] __attribute__((aligned(1)));
extern const uint8_t gm_cps1bptmplv[146] __attribute__((aligned(1)));
extern const uint8_t gm_cq00jt7a9b6[7] __attribute__((aligned(1)));
extern const uint8_t gm_cq1tjr228o4[5] __attribute__((aligned(1)));
extern const uint8_t gm_cq5tmp9hkoj[26] __attribute__((aligned(1)));
extern const uint8_t gm_cqdi2a3hgin[16] __attribute__((aligned(1)));
extern const uint8_t gm_cqeego7bgb4[98] __attribute__((aligned(1)));
extern const uint8_t gm_cqfoban7l5a[4] __attribute__((aligned(1)));
extern const uint8_t gm_cqghk0mki30[43] __attribute__((aligned(1)));
extern const uint8_t gm_cqhm1dum488[44] __attribute__((aligned(1)));
extern const uint8_t gm_cql4mjtqcjn[13] __attribute__((aligned(1)));
extern const uint8_t gm_cqlde1925ht[8] __attribute__((aligned(1)));
extern const uint8_t gm_cqm2a6i3c0a[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqm5n0ldo0h[13] __attribute__((aligned(1)));
extern const uint8_t gm_cqma2eq6ij1[80] __attribute__((aligned(1)));
extern const uint8_t gm_cqn2mciirkb[9] __attribute__((aligned(1)));
extern const uint8_t gm_cqob62t69si[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqr9rvarpt8[11] __attribute__((aligned(1)));
extern const uint8_t gm_cqtn1r3tf68[2] __attribute__((aligned(1)));
extern const uint8_t gm_cr19i88nd9q[10] __attribute__((aligned(1)));
extern const uint8_t gm_cr3n78hm3bn[50] __attribute__((aligned(1)));
extern const uint8_t gm_cr6pbl1t9dp[25] __attribute__((aligned(1)));
extern const uint8_t gm_cr7rlusdtcd[13] __attribute__((aligned(1)));
extern const uint8_t gm_crd2ge22119[6] __attribute__((aligned(1)));
extern const uint8_t gm_crddmct55sq[8] __attribute__((aligned(1)));
extern const uint8_t gm_crdvtrvtbi3[14] __attribute__((aligned(1)));
extern const uint8_t gm_cre7u6dhl25[15] __attribute__((aligned(1)));
extern const uint8_t gm_credf759dhv[29] __attribute__((aligned(1)));
extern const uint8_t gm_crgf9erj2li[11] __attribute__((aligned(1)));
extern const uint8_t gm_crhm0vcq8u6[10] __attribute__((aligned(1)));
extern const uint8_t gm_crqtf8q1q5l[13] __attribute__((aligned(1)));
extern const uint8_t gm_crttk8o9485[9] __attribute__((aligned(1)));
extern const uint8_t gm_crvhai9iag7[35] __attribute__((aligned(1)));
extern const uint8_t gm_crvli5t9jj7[60] __attribute__((aligned(1)));
extern const uint8_t gm_cs6huovr9du[46] __attribute__((aligned(1)));
extern const uint8_t gm_cs7mo4s633e[4] __attribute__((aligned(1)));
extern const uint8_t gm_csd3ps100do[21] __attribute__((aligned(1)));
extern const uint8_t gm_csehpqiri33[14] __attribute__((aligned(1)));
extern const uint8_t gm_csg6s4f266b[12] __attribute__((aligned(1)));
extern const uint8_t gm_csggqjbh6aa[7] __attribute__((aligned(1)));
extern const uint8_t gm_csl3cu0mjg2[19] __attribute__((aligned(1)));
extern const uint8_t gm_csldcr3pgm3[3] __attribute__((aligned(1)));
extern const uint8_t gm_cslsq4l73kp[3] __attribute__((aligned(1)));
extern const uint8_t gm_csm27dbgg59[20] __attribute__((aligned(1)));
extern const uint8_t gm_csrii286t1u[5] __attribute__((aligned(1)));
extern const uint8_t gm_csrkakoja9p[11] __attribute__((aligned(1)));
extern const uint8_t gm_csti71l2ck1[17] __attribute__((aligned(1)));
extern const uint8_t gm_csv90mq299g[231] __attribute__((aligned(1)));
extern const uint8_t gm_ct1odh8b6pq[12] __attribute__((aligned(1)));
extern const uint8_t gm_ct2lqj0i8jn[112] __attribute__((aligned(1)));
extern const uint8_t gm_ct8r01i0mu4[13] __attribute__((aligned(1)));
extern const uint8_t gm_ctd8je0lupn[60] __attribute__((aligned(1)));
extern const uint8_t gm_ctecheielfa[1] __attribute__((aligned(1)));
extern const uint8_t gm_ctl5roav6p4[8] __attribute__((aligned(1)));
extern const uint8_t gm_ctllhfa9fbt[9] __attribute__((aligned(1)));
extern const uint8_t gm_ctn7jon5qtm[26] __attribute__((aligned(1)));
extern const uint8_t gm_cto2efpgimf[7] __attribute__((aligned(1)));
extern const uint8_t gm_ctql784ua4d[3] __attribute__((aligned(1)));
extern const uint8_t gm_ctqvmqummpu[167] __attribute__((aligned(1)));
extern const uint8_t gm_ctr1s8fvopi[58] __attribute__((aligned(1)));
extern const uint8_t gm_ctra10i5avi[21] __attribute__((aligned(1)));
extern const uint8_t gm_cttkical913[11] __attribute__((aligned(1)));
extern const uint8_t gm_cu7o6qqamdf[77] __attribute__((aligned(1)));
extern const uint8_t gm_cualraj2v0q[15] __attribute__((aligned(1)));
extern const uint8_t gm_cubo88ud89t[3] __attribute__((aligned(1)));
extern const uint8_t gm_cujjhoktdvt[41] __attribute__((aligned(1)));
extern const uint8_t gm_cunll0efv2j[11] __attribute__((aligned(1)));
extern const uint8_t gm_cusghn4ulsf[44] __attribute__((aligned(1)));
extern const uint8_t gm_cutqqbo7hh7[5] __attribute__((aligned(1)));
extern const uint8_t gm_cuuf7a203o7[1] __attribute__((aligned(1)));
extern const uint8_t gm_cv1k0tlnra9[4] __attribute__((aligned(1)));
extern const uint8_t gm_cv71b3tqo13[13] __attribute__((aligned(1)));
extern const gm_cv98ob7u5a4_t gm_cv98ob7u5a4[1] __attribute__((aligned(8)));
extern const uint8_t gm_cvaocofphil[4] __attribute__((aligned(1)));
extern const uint8_t gm_cve7t1vcj4u[10] __attribute__((aligned(1)));
extern const uint8_t gm_cvm8996eie1[25] __attribute__((aligned(1)));
extern const uint8_t gm_cvo7eq5o8ji[13] __attribute__((aligned(1)));
extern const uint8_t gm_cvstm8ou34t[1] __attribute__((aligned(1)));
extern const uint8_t gm_cvtu5mte568[5] __attribute__((aligned(1)));
extern const uint8_t gm_cvutccafhbd[13] __attribute__((aligned(1)));
extern const uint8_t gm_cvvj36v1lno[12] __attribute__((aligned(1)));
extern void *const gm_hl6i2sugq9ka[];
extern void *const gm_hl7dmc8rcn19[];
extern void *const gm_hl7dmc8rcn19_sso7d0d[];
extern void *const gm_hl7q7uc0de81[];
extern void *const gm_hlavq7hvahb3[];
extern void *const gm_hlihi5oq6u3q[];
extern void *const gm_hll6l7iv8cq2[];
extern void *const gm_hlogo4pcl5em[];
extern void *const gm_hlqm5bbp9520_sso7d0d[];
extern void *const gm_hlu5s3smv1dg[];
extern const gm_k3o95q08cbk_t gm_k3o95q08cbk[1] __attribute__((aligned(8)));
extern const gm_k4i0jaijeuh_t gm_k4i0jaijeuh[1] __attribute__((aligned(8)));
extern const gm_k4iff2n4q2q_t gm_k4iff2n4q2q[1] __attribute__((aligned(8)));
extern const gm_k78o1gv2aea_t gm_k78o1gv2aea[1] __attribute__((aligned(8)));
extern const gm_k8373ms9f8l_t gm_k8373ms9f8l[1] __attribute__((aligned(8)));
extern const gm_ka997j1pdm7_t gm_ka997j1pdm7[1] __attribute__((aligned(8)));
extern const gm_kbfa5mqttdv_t gm_kbfa5mqttdv[1] __attribute__((aligned(8)));
extern const gm_kboeaci7u3r_t gm_kboeaci7u3r[1] __attribute__((aligned(8)));
extern const gm_kbsqalkcupf_t gm_kbsqalkcupf[1] __attribute__((aligned(8)));
extern const gm_kceetpd3g85_t gm_kceetpd3g85[1] __attribute__((aligned(8)));
extern const gm_kdvrlsu40v3_t gm_kdvrlsu40v3[1] __attribute__((aligned(8)));
extern const gm_ke1o9nchpfo_t gm_ke1o9nchpfo[1] __attribute__((aligned(8)));
extern const gm_kibr35ilp54_t gm_kibr35ilp54[1] __attribute__((aligned(8)));
extern const gm_kjfj7vb8sn3_t gm_kjfj7vb8sn3[1] __attribute__((aligned(8)));
extern const gm_kksbkr085jq_t gm_kksbkr085jq[1] __attribute__((aligned(8)));
extern const gm_kl1t9usf1va_t gm_kl1t9usf1va[1] __attribute__((aligned(8)));
extern const gm_kmnalubd2lf_t gm_kmnalubd2lf[1] __attribute__((aligned(8)));
extern const gm_knjegli7s8j_t gm_knjegli7s8j[1] __attribute__((aligned(8)));
extern const gm_kojtndgobcj_t gm_kojtndgobcj[1] __attribute__((aligned(8)));
extern const gm_kolj4fg0u25_t gm_kolj4fg0u25[1] __attribute__((aligned(8)));
extern const gm_kppf7rmfvgk_t gm_kppf7rmfvgk[1] __attribute__((aligned(8)));
extern const gm_kqc13m8a50q_t gm_kqc13m8a50q[1] __attribute__((aligned(8)));
extern const gm_kvi5lob0ltm_t gm_kvi5lob0ltm[1] __attribute__((aligned(8)));
extern const gm_kvp9m9fg1c2_t gm_kvp9m9fg1c2[1] __attribute__((aligned(8)));
extern const uint8_t gm_s0116oq3lk1rs[4];
extern const uint8_t gm_s01f4b8qs4qp5[16];
extern const uint8_t gm_s01kcog235p88[45];
extern const uint8_t gm_s03c24qg7i06q[13];
extern const uint8_t gm_s03pmf867dcsr[2];
extern const uint8_t gm_s04a35h53le03[43];
extern const uint8_t gm_s06nnq6fe98bg[53];
extern const uint8_t gm_s089if5c0b668[6];
extern const uint8_t gm_s08dcqdp58r5f[3];
extern const uint8_t gm_s08olofbep0dd[14];
extern const uint8_t gm_s0963m82avtn1[23];
extern const uint8_t gm_s09fhtm8l4rep[4];
extern const uint8_t gm_s0ajhhgcemkg1[18];
extern const uint8_t gm_s0b4nsmmmqukr[12];
extern const uint8_t gm_s0eudsv4chfi5[44];
extern const uint8_t gm_s0irgfjsc3pat[76];
extern const uint8_t gm_s0jbakoflqfkm[2];
extern const uint8_t gm_s0r71f5repum2[21];
extern const uint8_t gm_s0rf6vfaape8f[69];
extern const uint8_t gm_s0rhh4q7cpm4k[20];
extern const uint8_t gm_s0sgp82v8se7l[11];
extern const uint8_t gm_s0tcmdi0f1hme[46];
extern const uint8_t gm_s15gg5sblr4kl[4];
extern const uint8_t gm_s170memutnvs0[19];
extern const uint8_t gm_s174sqhpcliev[43];
extern const uint8_t gm_s19ndlkgdtviu[6];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1b5tn3crejqs[11];
extern const uint8_t gm_s1b80v2hb8d4l[72];
extern const uint8_t gm_s1c4sfff8ac39[7];
extern const uint8_t gm_s1d673tn03i3r[5];
extern const uint8_t gm_s1emqv9srjhhk[38];
extern const uint8_t gm_s1faagcukkgns[10];
extern const uint8_t gm_s1fsfd0lcgf8e[17];
extern const uint8_t gm_s1g2ac815dje3[15];
extern const uint8_t gm_s1g69u68g0ra5[3];
extern const uint8_t gm_s1h7h9updp99l[54];
extern const uint8_t gm_s1i8hjt8pk6kt[39];
extern const uint8_t gm_s1idibqkta392[7];
extern const uint8_t gm_s1k6vrpuaktdj[13];
extern const uint8_t gm_s1mgkad218qag[19];
extern const uint8_t gm_s1nt8u0pgo6vn[17];
extern const uint8_t gm_s1o4icq3bp9ot[31];
extern const uint8_t gm_s1pfh89airaa0[13];
extern const uint8_t gm_s1pmmpf8t54g4[23];
extern const uint8_t gm_s1s3m1fet79ge[7];
extern const uint8_t gm_s1u0odc4938o8[58];
extern const uint8_t gm_s1uq73uineubo[35];
extern const uint8_t gm_s21oa7eufb59l[58];
extern const uint8_t gm_s23t712hkqlmp[5];
extern const uint8_t gm_s244ts3klchej[25];
extern const uint8_t gm_s24chpb914bep[6];
extern const uint8_t gm_s24s9g8r9gc0v[7];
extern const uint8_t gm_s26ul1d5snk55[9];
extern const uint8_t gm_s27tmg3h56aru[53];
extern const uint8_t gm_s2aj89r6sdims[28];
extern const uint8_t gm_s2c2r23li2if2[8];
extern const uint8_t gm_s2cgbvfh1b7rp[6];
extern const uint8_t gm_s2esb38j7hkqv[31];
extern const uint8_t gm_s2g22j1o1t23e[4];
extern const uint8_t gm_s2gtin895e08a[18];
extern const uint8_t gm_s2kieedtscsk1[12];
extern const uint8_t gm_s2lcii16lv48g[9];
extern const uint8_t gm_s2lldqflqcpmt[3];
extern const uint8_t gm_s2lvi3hi0vkjl[30];
extern const uint8_t gm_s2qcdb7brsccv[123];
extern const uint8_t gm_s2uam2aooc619[4];
extern const uint8_t gm_s2uca39k7srr5[13];
extern const uint8_t gm_s2uphqpvb2vhh[4];
extern const uint8_t gm_s2urait735ofq[5];
extern const uint8_t gm_s32oh2ue3o8m5[8];
extern const uint8_t gm_s338jbcmhh92n[20];
extern const uint8_t gm_s33h2lce46bnm[9];
extern const uint8_t gm_s34hhp1ucrags[12];
extern const uint8_t gm_s36eqnq31lemp[29];
extern const uint8_t gm_s378kfmdl5enf[17];
extern const uint8_t gm_s38rtd27u976k[15];
extern const uint8_t gm_s38tls6kgrac3[19];
extern const uint8_t gm_s398novfl4jrd[5];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s3d3pns6au9om[61];
extern const uint8_t gm_s3dflsv7jdvmc[44];
extern const uint8_t gm_s3e818t2qbjbh[5];
extern const uint8_t gm_s3erfe82rop7u[5];
extern const uint8_t gm_s3fj8brek97co[86];
extern const uint8_t gm_s3kb1co7e63ka[37];
extern const uint8_t gm_s3la5l2o2cgbq[43];
extern const uint8_t gm_s3lik4tvvjana[65];
extern const uint8_t gm_s3ndsddjcvskd[3];
extern const uint8_t gm_s3o2km4i906va[32];
extern const uint8_t gm_s3ol5q9br79vf[8];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3p17h7dbk8us[8];
extern const uint8_t gm_s3p8lcj7mb79t[35];
extern const uint8_t gm_s3t7gv740qicd[10];
extern const uint8_t gm_s3thrieq7sddl[23];
extern const uint8_t gm_s403c4opvpe1m[86];
extern const uint8_t gm_s40jlud5pi248[16];
extern const uint8_t gm_s41bap0m04tt9[12];
extern const uint8_t gm_s445l04715lt3[37];
extern const uint8_t gm_s480gcu6od53p[61];
extern const uint8_t gm_s49hc37hqf8v6[13];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4bf0k692g3lg[29];
extern const uint8_t gm_s4ecdm0blb1vb[3];
extern const uint8_t gm_s4efr72f9s8j4[29];
extern const uint8_t gm_s4ehc7fsh7k20[42];
extern const uint8_t gm_s4ehfliahvei9[6];
extern const uint8_t gm_s4h2qpm1qm9a0[8];
extern const uint8_t gm_s4hd92lokmtot[4];
extern const uint8_t gm_s4hpf7ii3vj1c[4];
extern const uint8_t gm_s4jglh3q4fib8[12];
extern const uint8_t gm_s4jmvuc273b30[12];
extern const uint8_t gm_s4k36hl9k22np[63];
extern const uint8_t gm_s4kk89a9g8p84[146];
extern const uint8_t gm_s4kq1149c9fl2[55];
extern const uint8_t gm_s4lahodm6u7jp[346];
extern const uint8_t gm_s4nddosr4taav[5];
extern const uint8_t gm_s4p53khe03les[18];
extern const uint8_t gm_s4q8cddc9473e[14];
extern const uint8_t gm_s4qt17ehf3kel[16];
extern const uint8_t gm_s4s1nl0uacdl1[22];
extern const uint8_t gm_s50pmptf3idds[2];
extern const uint8_t gm_s512m3mlvu0cv[106];
extern const uint8_t gm_s516pv14t5t6i[73];
extern const uint8_t gm_s51lfi73niqcd[62];
extern const uint8_t gm_s521on3hdq96i[4];
extern const uint8_t gm_s52n7ji3kulf2[29];
extern const uint8_t gm_s54i43u46bmip[3];
extern const uint8_t gm_s55bilge3vko0[13];
extern const uint8_t gm_s55g9qp4arkn7[8];
extern const uint8_t gm_s57ct9vc6npm4[7];
extern const uint8_t gm_s585om8jb9mop[25];
extern const uint8_t gm_s588gob2um10i[2];
extern const uint8_t gm_s5911prgv28o1[7];
extern const uint8_t gm_s5fdm0n0s8bq4[30];
extern const uint8_t gm_s5gkjub7hejc1[9];
extern const uint8_t gm_s5k6emuk51u47[27];
extern const uint8_t gm_s5pra70i8o734[14];
extern const uint8_t gm_s5rdhbsvrn9u0[18];
extern const uint8_t gm_s5rmuhkvc1mre[16];
extern const uint8_t gm_s5u2kh0r9cm9p[7];
extern const uint8_t gm_s5vn66tnlipdf[19];
extern const uint8_t gm_s619rbci7p06v[20];
extern const uint8_t gm_s65khs4s753q2[11];
extern const uint8_t gm_s6crgcpmbnbjd[11];
extern const uint8_t gm_s6edv34i5303h[15];
extern const uint8_t gm_s6g8mt9e5cjjr[11];
extern const uint8_t gm_s6gnskloov1dv[15];
extern const uint8_t gm_s6jlko9gsl7im[26];
extern const uint8_t gm_s6k5k2kcfu4ll[10];
extern const uint8_t gm_s6l4819n1e7ou[9];
extern const uint8_t gm_s6lr92ekld44s[13];
extern const uint8_t gm_s6mq991cbd8md[53];
extern const uint8_t gm_s6nvt2r5tjr5j[16];
extern const uint8_t gm_s6pnfrub0rj1t[6];
extern const uint8_t gm_s6qvm08vrap69[4];
extern const uint8_t gm_s6srmcrvka8iq[32];
extern const uint8_t gm_s6t4r831mukdr[3];
extern const uint8_t gm_s6u49d04cqlg1[17];
extern const uint8_t gm_s6uis6ovn881c[9];
extern const uint8_t gm_s6unagr666v56[22];
extern const uint8_t gm_s6vmoui2ivq06[10];
extern const uint8_t gm_s6vstugpp3ivo[58];
extern const uint8_t gm_s71u85v3jrj86[63];
extern const uint8_t gm_s72phirci8af3[25];
extern const uint8_t gm_s72spi38glhvs[10];
extern const uint8_t gm_s74m4oebok8ai[11];
extern const uint8_t gm_s759q7smc97t0[75];
extern const uint8_t gm_s75snq6p722c8[19];
extern const uint8_t gm_s7628qergfok6[11];
extern const uint8_t gm_s76ovr591an92[4];
extern const uint8_t gm_s79m5echv69dr[14];
extern const uint8_t gm_s7afre9utfb7n[8];
extern const uint8_t gm_s7cks7bv4b1j4[28];
extern const uint8_t gm_s7f20jcvi8b21[16];
extern const uint8_t gm_s7f8bb20dn4gg[21];
extern const uint8_t gm_s7g83ihd4jcg1[35];
extern const uint8_t gm_s7kg16l1bme6s[11];
extern const uint8_t gm_s7lhmo4917v63[31];
extern const uint8_t gm_s7mhpbh399e5s[4];
extern const uint8_t gm_s7mmjn8cgbhv8[67];
extern const uint8_t gm_s7nnecs6i9eki[41];
extern const uint8_t gm_s7o8jjfu3gn58[15];
extern const uint8_t gm_s7pgps43h1eg7[41];
extern const uint8_t gm_s7rk1k9jrjscv[81];
extern const uint8_t gm_s7rltjaeh634d[11];
extern const uint8_t gm_s7suf3349hm4t[13];
extern const uint8_t gm_s7t1ot7rgnuch[11];
extern const uint8_t gm_s7u0p3hthk80r[9];
extern const uint8_t gm_s80u5sm4vuf6u[6];
extern const uint8_t gm_s81dvppjuktle[9];
extern const uint8_t gm_s84bra4h6kp3s[57];
extern const uint8_t gm_s84q77vt7v2pf[6];
extern const uint8_t gm_s8av0350tfnk3[20];
extern const uint8_t gm_s8b01h2tetj3e[45];
extern const uint8_t gm_s8c4bejqsu1da[48];
extern const uint8_t gm_s8ctm0r9etgnl[48];
extern const uint8_t gm_s8e72gdumihb1[7];
extern const uint8_t gm_s8kfjp2od2jrl[51];
extern const uint8_t gm_s8kr43nig4sns[8];
extern const uint8_t gm_s8m5q4i8uoe5j[6];
extern const uint8_t gm_s8m8lg034q48k[23];
extern const uint8_t gm_s8qpjmalo4drt[13];
extern const uint8_t gm_s8r46csif2nbi[4];
extern const uint8_t gm_s8ro53eq54s60[44];
extern const uint8_t gm_s8rv63m5o5imh[9];
extern const uint8_t gm_s8smqaa2ks5mb[9];
extern const uint8_t gm_s8vr59fbqtsbn[10];
extern const uint8_t gm_s90knrndp135m[6];
extern const uint8_t gm_s93ft79mfnlvp[10];
extern const uint8_t gm_s94a48vj74t8b[74];
extern const uint8_t gm_s959ni36b80a4[4];
extern const uint8_t gm_s965n8o245s16[10];
extern const uint8_t gm_s966nqk7bt67q[19];
extern const uint8_t gm_s96bbamhk00af[29];
extern const uint8_t gm_s99ll9oc7rh5u[15];
extern const uint8_t gm_s9a8dkouqsfgp[9];
extern const uint8_t gm_s9ahj85e3uamt[12];
extern const uint8_t gm_s9bggu8oepdvs[19];
extern const uint8_t gm_s9dq8mbgn8du3[35];
extern const uint8_t gm_s9eqc3kak4tak[23];
extern const uint8_t gm_s9ff7kbg5s1vv[10];
extern const uint8_t gm_s9ghiqsbifs82[49];
extern const uint8_t gm_s9hi985r6f61m[3];
extern const uint8_t gm_s9mgt1mkhtf42[6];
extern const uint8_t gm_s9mmepka9n2j2[10];
extern const uint8_t gm_s9r71kmnlqpv8[17];
extern const uint8_t gm_s9sfk4cm0i8u4[8];
extern const uint8_t gm_s9vg8k4mbj38f[22];
extern const uint8_t gm_sa05vipu6bbea[22];
extern const uint8_t gm_sa291memmphhk[15];
extern const uint8_t gm_sa2qid34u7vod[39];
extern const uint8_t gm_sa4ut4r0m2dkk[7];
extern const uint8_t gm_sa5jkah09l2ke[20];
extern const uint8_t gm_sa5kad76tohle[3];
extern const uint8_t gm_sa7refaf4ue56[45];
extern const uint8_t gm_sa9dtqeprt7kf[75];
extern const uint8_t gm_sa9ehjurfkhlj[17];
extern const uint8_t gm_saamkuuf6jrtf[8];
extern const uint8_t gm_saco8uvrm6fd3[4];
extern const uint8_t gm_saf3o40admn10[25];
extern const uint8_t gm_sag4ku07t2k8t[25];
extern const uint8_t gm_sal52ei1j638k[17];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_saqb7i299utsd[18];
extern const uint8_t gm_sars0lfrdmiq5[26];
extern const uint8_t gm_sat7ifv94mb2p[40];
extern const uint8_t gm_sav0q47tkm7j2[20];
extern const uint8_t gm_sb2g05uae0a5c[73];
extern const uint8_t gm_sb398tg9q30m5[6];
extern const uint8_t gm_sb3m1tn1btt4p[9];
extern const uint8_t gm_sb4luagqqd8ft[68];
extern const uint8_t gm_sb4m5qm2daehm[22];
extern const uint8_t gm_sb658vbovt6jg[37];
extern const uint8_t gm_sb7e7uf3pvdko[26];
extern const uint8_t gm_sb9ccvcdlp6nm[25];
extern const uint8_t gm_sba10rrt65cq4[7];
extern const uint8_t gm_sba439nre06r4[6];
extern const uint8_t gm_sbbgtkch3q4n5[3];
extern const uint8_t gm_sbdlpmcdardns[7];
extern const uint8_t gm_sbev23l7fen9q[26];
extern const uint8_t gm_sbfc2b8kquvq8[9];
extern const uint8_t gm_sbg7brok07hu6[26];
extern const uint8_t gm_sbg8fmrcjudlj[22];
extern const uint8_t gm_sbh8c2m99qc83[29];
extern const uint8_t gm_sbicj451tu4qm[4];
extern const uint8_t gm_sbjdqrlfpuoqj[4];
extern const uint8_t gm_sbjiv038rtlcj[4];
extern const uint8_t gm_sbldpr44kjle1[25];
extern const uint8_t gm_sbolq9au959ov[24];
extern const uint8_t gm_sbpf3hgo18oq5[52];
extern const uint8_t gm_sbpq7bsks48nf[21];
extern const uint8_t gm_sbqbp3u228b97[30];
extern const uint8_t gm_sbr6raqk787l2[10];
extern const uint8_t gm_sbse0oko82bp9[42];
extern const uint8_t gm_sbsurq5b3g8na[22];
extern const uint8_t gm_sbtnbgj3h592u[19];
extern const uint8_t gm_sbvmilijbiuka[26];
extern const uint8_t gm_sbvo1o52epaqq[4];
extern const uint8_t gm_sc003f3fvnij4[17];
extern const uint8_t gm_sc03pp1oj3q4k[7];
extern const uint8_t gm_sc1kj351fhr7a[28];
extern const uint8_t gm_sc2dqfde3kb47[10];
extern const uint8_t gm_sc2vklhcn26s8[20];
extern const uint8_t gm_sc37tjaf38s71[9];
extern const uint8_t gm_sc4uc8von90he[6];
extern const uint8_t gm_sc5p6b8d5c87a[13];
extern const uint8_t gm_sc6rpd4ht7619[4];
extern const uint8_t gm_scai7a7ojvpjh[19];
extern const uint8_t gm_scca34uh5mv1c[16];
extern const uint8_t gm_scdriceva0ei2[11];
extern const uint8_t gm_scdvfuibnc2bu[11];
extern const uint8_t gm_sciqh24mne54a[4];
extern const uint8_t gm_scl23lh8vt0j3[15];
extern const uint8_t gm_scl69k9ct9m19[16];
extern const uint8_t gm_scldd26k6fur2[38];
extern const uint8_t gm_scmupuja2g6ae[25];
extern const uint8_t gm_scnb9tl13g4lt[8];
extern const uint8_t gm_scq68dvp20iat[38];
extern const uint8_t gm_scqrlin5l437v[9];
extern const uint8_t gm_scr60nbumsj2h[25];
extern const uint8_t gm_scvb80fgq305s[11];
extern const uint8_t gm_sd1ldutuv1qfu[12];
extern const uint8_t gm_sd1p8cbphfkq4[156];
extern const uint8_t gm_sd1smnnii4cig[7];
extern const uint8_t gm_sd25v201ev3d4[30];
extern const uint8_t gm_sd3a17sd7gp5u[9];
extern const uint8_t gm_sd4ofobg476gr[13];
extern const uint8_t gm_sd77rk00a5btd[9];
extern const uint8_t gm_sd99er7oafmtu[17];
extern const uint8_t gm_sde2pekt9oc5v[4];
extern const uint8_t gm_sdi58fds59v3t[30];
extern const uint8_t gm_sdjp1iiokf034[25];
extern const uint8_t gm_sdk5dlg8jcakk[49];
extern const uint8_t gm_sdko2shp3619i[4];
extern const uint8_t gm_sdpmg51hc7l8e[13];
extern const uint8_t gm_sdq31tldc1ff5[20];
extern const uint8_t gm_sdslahffv7339[17];
extern const uint8_t gm_sdtg1f90mb3ek[44];
extern const uint8_t gm_sdtjos7av9cn7[22];
extern const uint8_t gm_sduaucpbcr6v5[69];
extern const uint8_t gm_sduk7s8m3amo6[12];
extern const uint8_t gm_sdvlm6i5s2j37[23];
extern const uint8_t gm_se01ng9cs6jft[7];
extern const uint8_t gm_se1o86tfofp2j[72];
extern const uint8_t gm_se24c7hpp401n[11];
extern const uint8_t gm_se4r520bkfair[18];
extern const uint8_t gm_se61bv3cn2p2r[18];
extern const uint8_t gm_se62v1mjbig2r[21];
extern const uint8_t gm_sea8ufbteru3g[16];
extern const uint8_t gm_secrjke11f3ph[13];
extern const uint8_t gm_sed3pofb5bu9b[26];
extern const uint8_t gm_sedq394prkqe4[10];
extern const uint8_t gm_sefndhhn10fqn[15];
extern const uint8_t gm_seg4idqqmijmd[34];
extern const uint8_t gm_sehat3g6ic3fn[50];
extern const uint8_t gm_sehf1ajl5jbrm[6];
extern const uint8_t gm_sejhkdc432rod[11];
extern const uint8_t gm_sejjhjco6f61p[8];
extern const uint8_t gm_sekndapa5m95n[12];
extern const uint8_t gm_sel0tu7gvv1na[4];
extern const uint8_t gm_sellfthspl9li[9];
extern const uint8_t gm_sep8ve6ec8tv7[24];
extern const uint8_t gm_sf0vapu8k8gna[42];
extern const uint8_t gm_sf11q243llaq5[33];
extern const uint8_t gm_sf24jo61ba8vn[23];
extern const uint8_t gm_sf5brl3u7mr5h[7];
extern const uint8_t gm_sf6i3pjks8s6u[21];
extern const uint8_t gm_sf70uj74f828j[30];
extern const uint8_t gm_sf9a2kg3eo1gs[2];
extern const uint8_t gm_sfad5qbegckoi[28];
extern const uint8_t gm_sfaklflcn39s4[11];
extern const uint8_t gm_sfch9mo7lqp8l[3];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfg8mkf2826qa[5];
extern const uint8_t gm_sfif278eeflhm[4];
extern const uint8_t gm_sfk6f4aqk56nc[10];
extern const uint8_t gm_sfkltptf1cpph[48];
extern const uint8_t gm_sflhdmiiuubcb[9];
extern const uint8_t gm_sfm0hseeqersg[25];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfmn0k0bati0o[87];
extern const uint8_t gm_sfnph9ql8pqb1[21];
extern const uint8_t gm_sfoqp2c3ao1a0[9];
extern const uint8_t gm_sfpnp190uvmtl[59];
extern const uint8_t gm_sfpradjdtiuev[11];
extern const uint8_t gm_sfq1ftd0939vg[7];
extern const uint8_t gm_sfq6b6v45hv1v[64];
extern const uint8_t gm_sfsrjkeonr0ad[51];
extern const uint8_t gm_sfv26hkjngt1i[6];
extern const uint8_t gm_sg12s7bns50dg[201];
extern const uint8_t gm_sg3acic2chh26[34];
extern const uint8_t gm_sg4u1qvcufkum[5];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg6iftc6c3tph[47];
extern const uint8_t gm_sg7ehu0788odv[8];
extern const uint8_t gm_sg7q4ebvc557r[14];
extern const uint8_t gm_sg82mujgottmf[25];
extern const uint8_t gm_sg8f7kt1n4uc5[48];
extern const uint8_t gm_sg972g96hnmsm[59];
extern const uint8_t gm_sg9f7nkpuurvt[74];
extern const uint8_t gm_sgankvlme129s[3];
extern const uint8_t gm_sgcf5d2ehk7co[12];
extern const uint8_t gm_sgeq7puuekvle[53];
extern const uint8_t gm_sgg8498ffjde3[10];
extern const uint8_t gm_sggm36eg9tkga[10];
extern const uint8_t gm_sggu41bl4dhcs[5];
extern const uint8_t gm_sgh1o65rai9bu[8];
extern const uint8_t gm_sgh4cf979ohjn[11];
extern const uint8_t gm_sghbvso9tgr95[12];
extern const uint8_t gm_sgie3las787c9[31];
extern const uint8_t gm_sglgjrjci6t1d[25];
extern const uint8_t gm_sgnue6os4vmvd[29];
extern const uint8_t gm_sgspc9im84cfh[25];
extern const uint8_t gm_sgur19lpnttci[7];
extern const uint8_t gm_sgvnpogt67see[6];
extern const uint8_t gm_sh337b2qsuvaf[5];
extern const uint8_t gm_sh4b8t54h2jna[49];
extern const uint8_t gm_sh5qb2l9hubh3[9];
extern const uint8_t gm_sh7dbt4gdrljc[19];
extern const uint8_t gm_sh7dg9dli11hk[50];
extern const uint8_t gm_sh9c5r5cfvvh4[32];
extern const uint8_t gm_shao7tho03fkj[17];
extern const uint8_t gm_shecus79pkigk[19];
extern const uint8_t gm_shem79vgdue54[5];
extern const uint8_t gm_sheokv0g7eanf[50];
extern const uint8_t gm_shepuag6qq1sl[21];
extern const uint8_t gm_shf2qm6r09lat[7];
extern const uint8_t gm_shgs4mhfo83d2[9];
extern const uint8_t gm_shhlfsve4gvoq[72];
extern const uint8_t gm_shi7nidbc64qf[4];
extern const uint8_t gm_shlds5pd69pfn[16];
extern const uint8_t gm_shmmkvp83pr05[18];
extern const uint8_t gm_shn4b04riimu9[14];
extern const uint8_t gm_shntnl6m6g3am[27];
extern const uint8_t gm_shp2btrg6e14g[29];
extern const uint8_t gm_shquosh21q7fg[14];
extern const uint8_t gm_shsifme8hcenm[17];
extern const uint8_t gm_sht5iivcbi64u[12];
extern const uint8_t gm_shv4avtqvfr4p[6];
extern const uint8_t gm_shvsrhoqiq5c3[32];
extern const uint8_t gm_si2ks4lbjbojr[22];
extern const uint8_t gm_si36esftccfoa[32];
extern const uint8_t gm_si3gl13ja6i29[7];
extern const uint8_t gm_si416c0mdacrd[5];
extern const uint8_t gm_si7qrooamq5ei[26];
extern const uint8_t gm_siamquc19uikr[2];
extern const uint8_t gm_sic6qqim15h1p[15];
extern const uint8_t gm_sicq0s9qknrke[25];
extern const uint8_t gm_sif0dkn6qfr02[23];
extern const uint8_t gm_sii138mtijnlu[32];
extern const uint8_t gm_sil0do0eri7f7[44];
extern const uint8_t gm_silop0tio8u7e[105];
extern const uint8_t gm_sio6bogdhis0p[2];
extern const uint8_t gm_sio9tu2ig98ap[21];
extern const uint8_t gm_siqaapb0mqsrg[14];
extern const uint8_t gm_sirn403kqiulo[29];
extern const uint8_t gm_sis7td48ftki1[651];
extern const uint8_t gm_sismcavhg9rl5[24];
extern const uint8_t gm_sitfp4vhvj1ba[72];
extern const uint8_t gm_situapcg7atp6[3];
extern const uint8_t gm_sj3b1lpko84b7[21];
extern const uint8_t gm_sj5itstenu9mg[12];
extern const uint8_t gm_sj6ih18t5qqaf[36];
extern const uint8_t gm_sj70rum4dd30i[18];
extern const uint8_t gm_sj7sbm8e8u97n[5];
extern const uint8_t gm_sj815koajgkmb[6];
extern const uint8_t gm_sjbtn8nt9amae[3];
extern const uint8_t gm_sjcm18p35o9rq[4];
extern const uint8_t gm_sjdp8sdklbijb[26];
extern const uint8_t gm_sjeopa747clpb[4];
extern const uint8_t gm_sjeqed5d3f5pb[26];
extern const uint8_t gm_sjf6sle93kf3b[18];
extern const uint8_t gm_sjf84a8ajg52k[3];
extern const uint8_t gm_sjfdnh735o7f8[5];
extern const uint8_t gm_sjfrmur8rvp24[34];
extern const uint8_t gm_sjgjjqhek1h0r[17];
extern const uint8_t gm_sjh6cl9hs66k6[37];
extern const uint8_t gm_sjhi85r5ki9g5[23];
extern const uint8_t gm_sjltai3b82h79[4];
extern const uint8_t gm_sjnkguo0atpm5[3];
extern const uint8_t gm_sjsokj7ll1qcv[76];
extern const uint8_t gm_sk024chguo1g1[9];
extern const uint8_t gm_sk0g3po7mv29v[12];
extern const uint8_t gm_sk0kqh2pa96ut[73];
extern const uint8_t gm_sk0r84vdcvmnk[13];
extern const uint8_t gm_sk16sqfpds4ga[18];
extern const uint8_t gm_sk175hsmu7b99[22];
extern const uint8_t gm_sk2oomiuvp44g[6];
extern const uint8_t gm_sk2sae8qmnmbb[31];
extern const uint8_t gm_sk30h53vgth78[23];
extern const uint8_t gm_sk4ngmln4b1g3[21];
extern const uint8_t gm_sk58ngu8da4p7[101];
extern const uint8_t gm_sk6889kd59up6[60];
extern const uint8_t gm_sk754mj3p1el6[2];
extern const uint8_t gm_sk89mcfpevgf2[16];
extern const uint8_t gm_ska15gu934h1b[17];
extern const uint8_t gm_skaj7alg7fv7e[49];
extern const uint8_t gm_skfniirr0r2gc[63];
extern const uint8_t gm_skfo9c0nr3nrd[50];
extern const uint8_t gm_skgt6tmaq1pnt[5];
extern const uint8_t gm_skhcthij717g7[11];
extern const uint8_t gm_skhh714mlpjei[34];
extern const uint8_t gm_skm48m2qkkghv[116];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_skpl66e1qvhab[8];
extern const uint8_t gm_skqas99ada0fa[26];
extern const uint8_t gm_skqf89fdi6p8e[12];
extern const uint8_t gm_skr3v6bd9t3ir[59];
extern const uint8_t gm_skr5vsm3evt1r[36];
extern const uint8_t gm_skrj4540qohca[37];
extern const uint8_t gm_sktf16uersaon[9];
extern const uint8_t gm_sl0kpeuro9al4[23];
extern const uint8_t gm_sl0n65k3lfps6[18];
extern const uint8_t gm_sl1a3p7pocs82[15];
extern const uint8_t gm_sl1botv4tp1fk[58];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl4ar79uq2fob[99];
extern const uint8_t gm_sl4ilt8nbcp28[15];
extern const uint8_t gm_sl76l3ck7i5k4[23];
extern const uint8_t gm_sl98r83mjie0f[36];
extern const uint8_t gm_sl9dbf0dicmme[39];
extern const uint8_t gm_slcnede7c2i4t[34];
extern const uint8_t gm_sldjvqvpa1t8p[16];
extern const uint8_t gm_sle6a93dn88l8[26];
extern const uint8_t gm_slesu34uaqc84[37];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_slhaa12fa8am5[24];
extern const uint8_t gm_slhn8pdajq30h[65];
extern const uint8_t gm_sljj5lb6g47i1[38];
extern const uint8_t gm_sljn8aau5qd4v[23];
extern const uint8_t gm_slk4m2cppcp75[23];
extern const uint8_t gm_slkbsna7iu7da[13];
extern const uint8_t gm_sllk0j4if03tr[11];
extern const uint8_t gm_slm25hfg2udo4[8];
extern const uint8_t gm_slnbdrs18rons[6];
extern const uint8_t gm_slpjnnki5g0r0[25];
extern const uint8_t gm_slq58vfha8k9h[2];
extern const uint8_t gm_slstf59uevcv9[9];
extern const uint8_t gm_slvvpj912a5bg[4];
extern const uint8_t gm_sm11d8aha2bsh[19];
extern const uint8_t gm_sm33suus1tf48[54];
extern const uint8_t gm_sm41p5lb3vud9[17];
extern const uint8_t gm_sm5752b5mit4p[13];
extern const uint8_t gm_sm6ioruobq064[6];
extern const uint8_t gm_sm7odqe0d6lgu[23];
extern const uint8_t gm_smdscldu1a8hg[42];
extern const uint8_t gm_smdv045psk1u8[25];
extern const uint8_t gm_smeu8adf6pdko[38];
extern const uint8_t gm_smh12ad93nju6[45];
extern const uint8_t gm_smi31ifpstnmf[9];
extern const uint8_t gm_smjth8dldg6d0[59];
extern const uint8_t gm_sml1jlm4abpm3[24];
extern const uint8_t gm_smlck3hjdsj0b[30];
extern const uint8_t gm_smmorvjm786fv[44];
extern const uint8_t gm_smn70eda48mj3[33];
extern const uint8_t gm_smnk1cmb990al[7];
extern const uint8_t gm_smom6v4b4s28c[52];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smpl91sh0k8v4[9];
extern const uint8_t gm_smror2m9tsk7v[8];
extern const uint8_t gm_sn0css9oci407[53];
extern const uint8_t gm_sn0kh110541oo[23];
extern const uint8_t gm_sn1j4m1p1cnm1[83];
extern const uint8_t gm_sn1r957vteiku[8];
extern const uint8_t gm_sn1seggk13bop[4];
extern const uint8_t gm_sn3ltks10rrv7[8];
extern const uint8_t gm_sn46ieaokgrck[10];
extern const uint8_t gm_sn4o5fodoh7op[12];
extern const uint8_t gm_sn57mt8igjdaa[5];
extern const uint8_t gm_sn674iiiekfov[74];
extern const uint8_t gm_sn6a9hn5o9dif[45];
extern const uint8_t gm_sn7tl9jolqoj1[3];
extern const uint8_t gm_sn8c3ncqbb12q[8];
extern const uint8_t gm_sn8c4o9a7lthb[28];
extern const uint8_t gm_sn916351kmsu6[36];
extern const uint8_t gm_sn9b7u92b8vpk[15];
extern const uint8_t gm_sna4vk4o059d0[10];
extern const uint8_t gm_snatliogg065v[6];
extern const uint8_t gm_snbque26o7lbi[7];
extern const uint8_t gm_sncgl1t0uiqr4[17];
extern const uint8_t gm_sneh1858d1bko[20];
extern const uint8_t gm_snge4b9tsq8qc[8];
extern const uint8_t gm_sngj7pcs9ksq7[8];
extern const uint8_t gm_snkldl7hr4htt[4];
extern const uint8_t gm_snl36eh5psull[7];
extern const uint8_t gm_sno069vrt5g9q[4];
extern const uint8_t gm_snpp7pgdikfns[10];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_snrndjerbtt58[6];
extern const uint8_t gm_snroof36h89n5[7];
extern const uint8_t gm_snrto1ppd4v61[13];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_snv7mc8ntub24[48];
extern const uint8_t gm_so0fjssal2up1[45];
extern const uint8_t gm_so1ub93q801tl[65];
extern const uint8_t gm_so2okcd9d9cgi[53];
extern const uint8_t gm_so31suo0f62pk[13];
extern const uint8_t gm_so4g53vn8c2d4[8];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so70siafe1e7a[13];
extern const uint8_t gm_so8oee2j1e9l0[6];
extern const uint8_t gm_so9452qltkdlh[27];
extern const uint8_t gm_so99jjk23jgg8[5];
extern const uint8_t gm_so9c50giqp3gn[6];
extern const uint8_t gm_so9fi6r28770a[3];
extern const uint8_t gm_so9ldq1i41cj2[19];
extern const uint8_t gm_soa5tg48qb85s[22];
extern const uint8_t gm_soajcqnnsnidh[57];
extern const uint8_t gm_soaukr1udufqk[19];
extern const uint8_t gm_socbkiss431o8[18];
extern const uint8_t gm_soccldos8ktf2[17];
extern const uint8_t gm_sod9r7r024h9q[6];
extern const uint8_t gm_soimgd0jo62fr[28];
extern const uint8_t gm_sojpmv6gl0jac[12];
extern const uint8_t gm_sokap7vn66boo[53];
extern const uint8_t gm_sokol7c4qt12p[6];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_sopbumhmsvcgf[10];
extern const uint8_t gm_sor30tetra4nt[5];
extern const uint8_t gm_soso4l0tj1pgt[12];
extern const uint8_t gm_sov8mb7nclpkl[30];
extern const uint8_t gm_sovlckpk2gctr[16];
extern const uint8_t gm_sp0ce5j43v7u2[26];
extern const uint8_t gm_sp0l171g2m7ho[25];
extern const uint8_t gm_sp2cos6rmlsbv[51];
extern const uint8_t gm_sp37n01cv12uv[31];
extern const uint8_t gm_sp66nadh171v3[19];
extern const uint8_t gm_sp6arm6po2khp[20];
extern const uint8_t gm_sp6eh19rmca8b[36];
extern const uint8_t gm_sp920qd66qq8t[20];
extern const uint8_t gm_sp9ailodohkkj[40];
extern const uint8_t gm_sp9jtqh284d6q[10];
extern const uint8_t gm_spa4t2l419v39[14];
extern const uint8_t gm_spec9er6f839v[17];
extern const uint8_t gm_spgd6qbgum6c8[25];
extern const uint8_t gm_spgt2nbblhu8j[9];
extern const uint8_t gm_spicth2mans91[44];
extern const uint8_t gm_spit8mdn0781q[26];
extern const uint8_t gm_spmkn6krbjnjh[10];
extern const uint8_t gm_spnnqfjs7id3o[13];
extern const uint8_t gm_spnr89edksdqp[4];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_spoh8ft9n8oqt[4];
extern const uint8_t gm_spp2faaelnnt0[8];
extern const uint8_t gm_spp2t9pj35hcq[7];
extern const uint8_t gm_sppn2t3g9eo6g[24];
extern const uint8_t gm_spq70fpukdeb8[7];
extern const uint8_t gm_spr959sr1jhja[5];
extern const uint8_t gm_spracad02pj64[13];
extern const uint8_t gm_spvk46905osdv[32];
extern const uint8_t gm_sq3gi0chb3cs2[3];
extern const uint8_t gm_sq43o0crfp05h[18];
extern const uint8_t gm_sq44fbs78td4m[33];
extern const uint8_t gm_sq4a10jk2jerj[51];
extern const uint8_t gm_sq53ajg2dhrbb[49];
extern const uint8_t gm_sq58pm227uuk8[53];
extern const uint8_t gm_sq6v0u0m2nfv8[23];
extern const uint8_t gm_sqadouunp729f[67];
extern const uint8_t gm_sqaji2d91cvct[19];
extern const uint8_t gm_sqbeg0292ok95[7];
extern const uint8_t gm_sqebno1t889gt[33];
extern const uint8_t gm_sqgbsg6a0o87i[32];
extern const uint8_t gm_sqgvhurem2kn7[12];
extern const uint8_t gm_sqi8fcv4bi7s6[10];
extern const uint8_t gm_sqj30sl6emk0g[49];
extern const uint8_t gm_sqjh8kseu4lti[6];
extern const uint8_t gm_sqk4m1hc1n4b5[49];
extern const uint8_t gm_sql9r2b8fvivt[10];
extern const uint8_t gm_sqllcl53lfq39[10];
extern const uint8_t gm_sqmf3k0nnjf4r[4];
extern const uint8_t gm_sqmomruhb75c5[8];
extern const uint8_t gm_sqmpncmbmfe90[8];
extern const uint8_t gm_sqn4pcenn3reh[63];
extern const uint8_t gm_sqofj6305nq58[8];
extern const uint8_t gm_sqp133sovb148[25];
extern const uint8_t gm_sqqej1lv0o6au[6];
extern const uint8_t gm_sqqrk03ftms50[118];
extern const uint8_t gm_sqrd7hn8ek7nr[11];
extern const uint8_t gm_sqrfl54mgc34i[8];
extern const uint8_t gm_sqrjr8qjf37v8[17];
extern const uint8_t gm_sqrv416075ito[3];
extern const uint8_t gm_sqs6r7f5gl2vu[26];
extern const uint8_t gm_sqt8gk1nsci25[5];
extern const uint8_t gm_squr90ahaf9ht[13];
extern const uint8_t gm_sqvb27hiolbh8[11];
extern const uint8_t gm_sqvepl1893o5g[3];
extern const uint8_t gm_sqvmq8s6lkh1c[98];
extern const uint8_t gm_sr249jcbafdbm[8];
extern const uint8_t gm_sr29ed60si4re[7];
extern const uint8_t gm_sr2de8bl09ts8[30];
extern const uint8_t gm_sr2df1mc0vbea[4];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr5dv5eplgm5r[13];
extern const uint8_t gm_sr5nrafa4mlm6[19];
extern const uint8_t gm_sr64vq6s9ci7q[35];
extern const uint8_t gm_sr8du5b2u9c7v[33];
extern const uint8_t gm_sr8dujibvqj2g[82];
extern const uint8_t gm_sr8u9ifhjaq36[89];
extern const uint8_t gm_srb6jo7bihtpb[14];
extern const char gm_src2lvi3hi0vkjl[];
extern const char gm_src3m73omiakl12[];
extern const char gm_src3nt8pf0qk5gn[];
extern const char gm_src5bc4unh0r6k6[];
extern const char gm_src6c128h826nsg[];
extern const char gm_src6lm8esmv16p1[];
extern const char gm_srcb2hdor4f6g0q[];
extern const char gm_srcb7e7uf3pvdko[];
extern const char gm_srcbu4asq8trfta[];
extern const char gm_srcckqm4prfktot[];
extern const char gm_srcddjnq2mhhonr[];
extern const uint8_t gm_srcdse7u49kfq[9];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcfpg6jsb3cfp6[];
extern const char gm_srcfsgd7am8l08o[];
extern const char gm_srcfu9jja65n43a[];
extern const char gm_srcg5tbkoobn22q[];
extern const char gm_srcgn3g63pqsdup[];
extern const char gm_srch2l5nl06vsci[];
extern const char gm_srchntnl6m6g3am[];
extern const char gm_srcmj20te78r22f[];
extern const char gm_srcortc7ha7mjs2[];
extern const char gm_srcpasdlhudqeq3[];
extern const char gm_srcpgdn9lqvbb1r[];
extern const char gm_srcpmlh93537vbl[];
extern const char gm_srcr4rtaks1p4d4[];
extern const char gm_srcrcnt1ckksp3u[];
extern const char gm_srculpag43u4cfa[];
extern const char gm_srcv3b9otfi5rpg[];
extern const uint8_t gm_srefpimq1sas7[4];
extern const uint8_t gm_srge7749e05uu[16];
extern const uint8_t gm_srhs1fn12neea[33];
extern const uint8_t gm_srk8hgivpmv60[18];
extern const uint8_t gm_srmg4242g88aq[25];
extern const uint8_t gm_srn86a84qh2td[55];
extern const uint8_t gm_srne5d503fcjg[5];
extern const uint8_t gm_srnn7fn5ngpbk[17];
extern const uint8_t gm_sru9b7joelifi[61];
extern const uint8_t gm_sruees1a7v0hs[47];
extern const uint8_t gm_srv4dcfccuset[3];
extern const uint8_t gm_ss3tu1f38tkcj[6];
extern const uint8_t gm_ss5hh7jobk2ar[5];
extern const uint8_t gm_ss6fel88klhb5[113];
extern const uint8_t gm_ss6qrj79r47rb[70];
extern const uint8_t gm_ss88mk7b1rh87[18];
extern const uint8_t gm_ss98l3viggmg6[13];
extern const uint8_t gm_ssc48vnvhmmnh[9];
extern const uint8_t gm_sshlmlg0kjl8a[19];
extern const uint8_t gm_sshprkvgdnvlb[48];
extern const uint8_t gm_ssiesr1bpsq78[62];
extern const uint8_t gm_ssigpbgi88it3[4];
extern const uint8_t gm_ssiki4r0169jb[33];
extern const uint8_t gm_ssjfiacd3db12[14];
extern const uint8_t gm_ssjhh9bdn23jf[17];
extern const uint8_t gm_ssjosr2mioid4[12];
extern const uint8_t gm_ssjpne8pvea7e[23];
extern const uint8_t gm_sslt859lt3e1p[32];
extern const uint8_t gm_ssnnp97m1kei1[8];
extern const uint8_t gm_ssnu9a3et1ilt[6];
extern const uint8_t gm_sso11c17kdal7[35];
extern const uint8_t gm_sso1h04lhm0cu[32];
extern const uint8_t gm_sso47q408qu33[24];
extern const uint8_t gm_sspb2rj2e032s[13];
extern const uint8_t gm_st0l9v6pp5i7b[14];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const uint8_t gm_st5bsv3b3beg9[22];
extern const uint8_t gm_st5ie3cc6phk6[36];
extern const uint8_t gm_st6hj8v0h80gt[6];
extern const uint8_t gm_st6to3kuud2ge[46];
extern const uint8_t gm_st7fm661apctp[17];
extern const uint8_t gm_st7j9rqo01n3i[17];
extern const uint8_t gm_st8i5uhn201op[37];
extern const uint8_t gm_sta73b3lmod6c[30];
extern const uint8_t gm_stbtfovn5dhm4[5];
extern const uint8_t gm_stc3e0j0moc2h[5];
extern const uint8_t gm_stc6hgo9kskc3[8];
extern const uint8_t gm_stgfndqo1l714[13];
extern const uint8_t gm_stjafkt8gs4e7[13];
extern const uint8_t gm_stjfbh3ag5r41[52];
extern const uint8_t gm_stkm2m8f3okk8[18];
extern const uint8_t gm_stmsadvf54k73[3];
extern const uint8_t gm_sto98il7spahj[73];
extern const uint8_t gm_stol2i9gi9a35[18];
extern const uint8_t gm_str5cv7vo3ins[24];
extern const uint8_t gm_sts2e9lggtpr2[47];
extern const uint8_t gm_stucn95m8hs6h[9];
extern const uint8_t gm_su03its4kclfl[10];
extern const uint8_t gm_su274du674a98[38];
extern const uint8_t gm_su2c9m69n1vjb[31];
extern const uint8_t gm_su47efdfbgu1q[13];
extern const uint8_t gm_su4qhq4tf7vke[414];
extern const uint8_t gm_su5bsj1nioctr[22];
extern const uint8_t gm_su5deo5ejfk5g[33];
extern const uint8_t gm_su6mi500md00b[7];
extern const uint8_t gm_su70l0sh894sa[33];
extern const uint8_t gm_su7f9sbon2vv7[6];
extern const uint8_t gm_su981gl4jgjg2[3];
extern const uint8_t gm_suapcbuahu4i6[24];
extern const uint8_t gm_sub4382v1jjgm[9];
extern const uint8_t gm_suc8j26sg964k[5];
extern const uint8_t gm_sue4ionbe9lgh[21];
extern const uint8_t gm_suendu2vrbm6r[8];
extern const uint8_t gm_sufk3vqnaden1[3];
extern const uint8_t gm_sug64ltbhov0m[19];
extern const uint8_t gm_suh21tg0nqmfn[10];
extern const uint8_t gm_suhmdi1gd6hta[7];
extern const uint8_t gm_suiq4ou0s86ho[14];
extern const uint8_t gm_sujpen8u5kmon[10];
extern const uint8_t gm_sujqb5peare4g[6];
extern const uint8_t gm_sulgkejn2inql[7];
extern const uint8_t gm_suls9doo5jh0i[11];
extern const uint8_t gm_sun4qq3op5opf[7];
extern const uint8_t gm_sup9af88eqfm1[25];
extern const uint8_t gm_supm0bdjhbqad[12];
extern const uint8_t gm_suq2iqmhi931e[3];
extern const uint8_t gm_sut7mhrkhqp77[56];
extern const uint8_t gm_sut92jpq3kk88[11];
extern const uint8_t gm_suucd16gc847a[10];
extern const uint8_t gm_suuom57a6mmi7[31];
extern const uint8_t gm_suvh4o70k4cg3[28];
extern const uint8_t gm_sv02k1ik556bb[28];
extern const uint8_t gm_sv242olhg8pke[13];
extern const uint8_t gm_sv394jlms97cd[14];
extern const uint8_t gm_sv50rqlelu9jb[47];
extern const uint8_t gm_sv61f25m0b9gs[4];
extern const uint8_t gm_sv7ptc4il3v0u[15];
extern const uint8_t gm_sv89nb1qmpoaj[8];
extern const uint8_t gm_sv8s0ogr3iflj[8];
extern const uint8_t gm_svacokl3cteo0[26];
extern const uint8_t gm_svdd37ikql4fk[45];
extern const uint8_t gm_svftrp7hvam92[5];
extern const uint8_t gm_svhavo13qha5k[4];
extern const uint8_t gm_svhh21g5q0quu[25];
extern const uint8_t gm_svhvj3h6g939d[66];
extern const uint8_t gm_svkrgqfhch293[8];
extern const uint8_t gm_svkvl31jmj9ne[12];
extern const uint8_t gm_svpofgjtij7vj[4];
extern const uint8_t gm_svth7kg659g2i[13];
extern const uint8_t gm_svu4pa4qq20q7[6];
extern const uint8_t gm_svua787vprkp6[8];
extern const uint8_t gm_svv7om4nubgua[22];
extern const uint32_t gm_tpl00b67aeoiuop_i[];
extern const gm_spec *const gm_tpl00nmcu166crh_s[];
extern const gm_tmpl_piece gm_tpl00rv7vuig9ur_p[];
extern const gm_spec *const gm_tpl00rv7vuig9ur_s[];
extern const gm_tmpl gm_tpl016q9eabhmjs;
extern const uint32_t gm_tpl016q9eabhmjs_i[];
extern const gm_tmpl_piece gm_tpl016q9eabhmjs_p[];
extern const gm_spec *const gm_tpl016q9eabhmjs_s[];
extern const gm_tmpl_piece gm_tpl01783i1nc2v3_p[];
extern const uint32_t gm_tpl051t251mssfu_i[];
extern const gm_tmpl gm_tpl0dd4lq7ke94q;
extern const uint32_t gm_tpl0dd4lq7ke94q_i[];
extern const gm_tmpl_piece gm_tpl0dd4lq7ke94q_p[];
extern const gm_spec *const gm_tpl0dd4lq7ke94q_s[];
extern const uint32_t gm_tpl0djpliea0o38_i[];
extern const gm_spec *const gm_tpl0e4rd6ag9tqa_s[];
extern const gm_spec *const gm_tpl0e782j7cr191_s[];
extern const gm_tmpl gm_tpl0elencma14kh;
extern const uint32_t gm_tpl0elencma14kh_i[];
extern const gm_tmpl_piece gm_tpl0elencma14kh_p[];
extern const gm_spec *const gm_tpl0elencma14kh_s[];
extern const uint32_t gm_tpl0fdke0kkivcj_i[];
extern const gm_tmpl gm_tpl0j5bgvjcbn0u;
extern const uint32_t gm_tpl0j5bgvjcbn0u_i[];
extern const gm_tmpl_piece gm_tpl0j5bgvjcbn0u_p[];
extern const gm_spec *const gm_tpl0j5bgvjcbn0u_s[];
extern const gm_tmpl_piece gm_tpl0j5i33et5u62_p[];
extern const gm_tmpl_piece gm_tpl0lggla435q5r_p[];
extern const gm_tmpl_piece gm_tpl0o2pvt74r1jo_p[];
extern const gm_spec *const gm_tpl0oli8trq10sp_s[];
extern const gm_tmpl_piece gm_tpl0pva6pvhuq6i_p[];
extern const gm_tmpl_piece gm_tpl0q3rsndpu857_p[];
extern const uint32_t gm_tpl0qht8d5me9ih_i[];
extern const gm_spec *const gm_tpl0rcpsn4p91ap_s[];
extern const gm_spec *const gm_tpl0s5pedus6lo1_s[];
extern const gm_tmpl_piece gm_tpl0v0dinrpdv6d_p[];
extern const gm_tmpl gm_tpl10tenob4hk5k;
extern const uint32_t gm_tpl10tenob4hk5k_i[];
extern const gm_tmpl_piece gm_tpl10tenob4hk5k_p[];
extern const gm_spec *const gm_tpl10tenob4hk5k_s[];
extern const gm_tmpl gm_tpl128vde47jcsu;
extern const uint32_t gm_tpl128vde47jcsu_i[];
extern const gm_tmpl_piece gm_tpl128vde47jcsu_p[];
extern const gm_spec *const gm_tpl128vde47jcsu_s[];
extern const uint32_t gm_tpl12e8u6hvkejb_i[];
extern const gm_spec *const gm_tpl13c887f2o944_s[];
extern const uint32_t gm_tpl14b6qietv6bm_i[];
extern const uint32_t gm_tpl14n6ndgi62j1_i[];
extern const gm_tmpl_piece gm_tpl150n44984e0j_p[];
extern const gm_tmpl_piece gm_tpl15v8rvh46nek_p[];
extern const gm_spec *const gm_tpl15v8rvh46nek_s[];
extern const gm_tmpl_piece gm_tpl160sil3aago7_p[];
extern const uint32_t gm_tpl17l9mok2be4a_i[];
extern const gm_spec *const gm_tpl1a3usdkusvtq_s[];
extern const uint32_t gm_tpl1ab83ujsuesa_i[];
extern const gm_tmpl_piece gm_tpl1ab83ujsuesa_p[];
extern const gm_tmpl gm_tpl1f5t4gadpj5n;
extern const uint32_t gm_tpl1f5t4gadpj5n_i[];
extern const gm_tmpl_piece gm_tpl1f5t4gadpj5n_p[];
extern const gm_spec *const gm_tpl1f5t4gadpj5n_s[];
extern const gm_tmpl_piece gm_tpl1g7tc1f10noh_p[];
extern const gm_spec *const gm_tpl1gtefnja08ps_s[];
extern const gm_tmpl gm_tpl1ige45obm306;
extern const uint32_t gm_tpl1ige45obm306_i[];
extern const gm_tmpl_piece gm_tpl1ige45obm306_p[];
extern const gm_spec *const gm_tpl1ige45obm306_s[];
extern const gm_tmpl_piece gm_tpl1irt5kietk82_p[];
extern const gm_spec *const gm_tpl1jdo63itgjkn_s[];
extern const uint32_t gm_tpl1jgrbdjt2sm3_i[];
extern const gm_spec *const gm_tpl1kmako3cfauf_s[];
extern const gm_spec *const gm_tpl1nu6rmh8q2pa_s[];
extern const gm_tmpl_piece gm_tpl1pfe6dsac6dr_p[];
extern const gm_tmpl gm_tpl1rfj3tqlepqo;
extern const uint32_t gm_tpl1rfj3tqlepqo_i[];
extern const gm_tmpl_piece gm_tpl1rfj3tqlepqo_p[];
extern const gm_spec *const gm_tpl1rfj3tqlepqo_s[];
extern const gm_spec *const gm_tpl1sdu3l536hkg_s[];
extern const gm_spec *const gm_tpl1u24a06iag0n_s[];
extern const gm_spec *const gm_tpl21i1s6vvb3m4_s[];
extern const uint32_t gm_tpl24akea6083ka_i[];
extern const gm_tmpl_piece gm_tpl29pahnav2feq_p[];
extern const gm_spec *const gm_tpl2cu8a737thpj_s[];
extern const uint32_t gm_tpl2d7ij9b2sa2u_i[];
extern const uint32_t gm_tpl2mc2g7rvq97h_i[];
extern const gm_tmpl gm_tpl2n8jqp2rhn52;
extern const uint32_t gm_tpl2n8jqp2rhn52_i[];
extern const gm_tmpl_piece gm_tpl2n8jqp2rhn52_p[];
extern const gm_spec *const gm_tpl2n8jqp2rhn52_s[];
extern const gm_spec *const gm_tpl2u97uspakqd9_s[];
extern const gm_tmpl_piece gm_tpl3052vn0bjbcl_p[];
extern const gm_tmpl_piece gm_tpl3072uo9s1dtn_p[];
extern const gm_spec *const gm_tpl31lgghh3mal3_s[];
extern const gm_spec *const gm_tpl32a3esdpchum_s[];
extern const gm_tmpl_piece gm_tpl3cldid2v21cr_p[];
extern const uint32_t gm_tpl3crcnfsq9afg_i[];
extern const gm_tmpl_piece gm_tpl3d8co85so73o_p[];
extern const uint32_t gm_tpl3lqpj3d2egtb_i[];
extern const gm_tmpl gm_tpl3m6tjsa4flq8;
extern const uint32_t gm_tpl3m6tjsa4flq8_i[];
extern const gm_tmpl_piece gm_tpl3m6tjsa4flq8_p[];
extern const gm_spec *const gm_tpl3m6tjsa4flq8_s[];
extern const gm_tmpl gm_tpl3sg21sl0o56d;
extern const uint32_t gm_tpl3sg21sl0o56d_i[];
extern const gm_tmpl_piece gm_tpl3sg21sl0o56d_p[];
extern const gm_spec *const gm_tpl3sg21sl0o56d_s[];
extern const gm_tmpl gm_tpl3skngiao4gkl;
extern const uint32_t gm_tpl3skngiao4gkl_i[];
extern const gm_tmpl_piece gm_tpl3skngiao4gkl_p[];
extern const gm_spec *const gm_tpl3skngiao4gkl_s[];
extern const gm_spec *const gm_tpl3ttr7njhqa54_s[];
extern const gm_spec *const gm_tpl3vfd4n54b4lf_s[];
extern const gm_tmpl_piece gm_tpl4aenjc55fjmk_p[];
extern const gm_spec *const gm_tpl4aenjc55fjmk_s[];
extern const uint32_t gm_tpl4agldel7o6b2_i[];
extern const gm_tmpl_piece gm_tpl4bpbmadpmu1i_p[];
extern const gm_tmpl_piece gm_tpl4g1h0tr3apfi_p[];
extern const gm_tmpl gm_tpl4js09etrrdbl;
extern const uint32_t gm_tpl4js09etrrdbl_i[];
extern const gm_tmpl_piece gm_tpl4js09etrrdbl_p[];
extern const gm_spec *const gm_tpl4js09etrrdbl_s[];
extern const gm_tmpl_piece gm_tpl4s7g8d4v4djl_p[];
extern const uint32_t gm_tpl4vjhulqo9e1j_i[];
extern const gm_tmpl_piece gm_tpl4vjhulqo9e1j_p[];
extern const gm_tmpl_piece gm_tpl500h9j75csqa_p[];
extern const gm_spec *const gm_tpl51u3ki3ilqou_s[];
extern const gm_tmpl_piece gm_tpl55mhnmub0ffl_p[];
extern const gm_tmpl gm_tpl57akedje4fqc;
extern const uint32_t gm_tpl57akedje4fqc_i[];
extern const gm_tmpl_piece gm_tpl57akedje4fqc_p[];
extern const gm_spec *const gm_tpl57akedje4fqc_s[];
extern const gm_tmpl_piece gm_tpl59r7h6035548_p[];
extern const gm_spec *const gm_tpl59r7h6035548_s[];
extern const gm_spec *const gm_tpl5cgoa6ddohcv_s[];
extern const uint32_t gm_tpl5h4mc65ti3jt_i[];
extern const uint32_t gm_tpl5hraomijgptv_i[];
extern const gm_spec *const gm_tpl5i3t8j31ai9t_s[];
extern const gm_tmpl gm_tpl5ikuibflsuu2;
extern const uint32_t gm_tpl5ikuibflsuu2_i[];
extern const gm_tmpl_piece gm_tpl5ikuibflsuu2_p[];
extern const gm_spec *const gm_tpl5ikuibflsuu2_s[];
extern const gm_tmpl gm_tpl5ldtdub2029b;
extern const uint32_t gm_tpl5ldtdub2029b_i[];
extern const gm_tmpl_piece gm_tpl5ldtdub2029b_p[];
extern const gm_spec *const gm_tpl5ldtdub2029b_s[];
extern const uint32_t gm_tpl5m2t8us2v800_i[];
extern const gm_tmpl gm_tpl5opkscth21e3;
extern const uint32_t gm_tpl5opkscth21e3_i[];
extern const gm_tmpl_piece gm_tpl5opkscth21e3_p[];
extern const gm_spec *const gm_tpl5opkscth21e3_s[];
extern const gm_spec *const gm_tpl5pcqlvivvo1s_s[];
extern const gm_spec *const gm_tpl5q4rr3nd9637_s[];
extern const gm_tmpl_piece gm_tpl5qgrl10qvakk_p[];
extern const gm_spec *const gm_tpl5qkek6smv4rg_s[];
extern const uint32_t gm_tpl5qm9nkkj1gjg_i[];
extern const gm_tmpl gm_tpl5rd4283boomi;
extern const uint32_t gm_tpl5rd4283boomi_i[];
extern const gm_tmpl_piece gm_tpl5rd4283boomi_p[];
extern const gm_spec *const gm_tpl5rd4283boomi_s[];
extern const gm_spec *const gm_tpl5svfna5ij5ui_s[];
extern const gm_tmpl gm_tpl5uqj3jbiq5f0;
extern const uint32_t gm_tpl5uqj3jbiq5f0_i[];
extern const gm_tmpl_piece gm_tpl5uqj3jbiq5f0_p[];
extern const gm_spec *const gm_tpl5uqj3jbiq5f0_s[];
extern const gm_tmpl gm_tpl5vbp9fc0mpc1;
extern const uint32_t gm_tpl5vbp9fc0mpc1_i[];
extern const gm_tmpl_piece gm_tpl5vbp9fc0mpc1_p[];
extern const gm_spec *const gm_tpl5vbp9fc0mpc1_s[];
extern const gm_tmpl_piece gm_tpl606t7k5n88ss_p[];
extern const gm_spec *const gm_tpl60na9lt7qpkj_s[];
extern const gm_spec *const gm_tpl61n2hscg0et2_s[];
extern const gm_spec *const gm_tpl679meuua0qeo_s[];
extern const gm_tmpl_piece gm_tpl68ptcev1olm6_p[];
extern const gm_spec *const gm_tpl6bjoajp2fh2n_s[];
extern const uint32_t gm_tpl6d7dqphpmhs7_i[];
extern const gm_tmpl_piece gm_tpl6fas3mugop2g_p[];
extern const uint32_t gm_tpl6fm59pne5ng7_i[];
extern const gm_spec *const gm_tpl6jo4mmkdq2l1_s[];
extern const uint32_t gm_tpl6lglgm4h86cm_i[];
extern const uint32_t gm_tpl6lldue1mm65c_i[];
extern const gm_tmpl gm_tpl6lpvgmmqlalm;
extern const uint32_t gm_tpl6lpvgmmqlalm_i[];
extern const gm_tmpl_piece gm_tpl6lpvgmmqlalm_p[];
extern const gm_spec *const gm_tpl6lpvgmmqlalm_s[];
extern const gm_tmpl_piece gm_tpl6ou7bec1fkae_p[];
extern const gm_spec *const gm_tpl6ptbf3l6su1b_s[];
extern const uint32_t gm_tpl6rsespo9a6nq_i[];
extern const gm_spec *const gm_tpl6rsespo9a6nq_s[];
extern const gm_spec *const gm_tpl6s7ufou2uts6_s[];
extern const uint32_t gm_tpl70tkged35ahl_i[];
extern const gm_tmpl_piece gm_tpl729pobd112ab_p[];
extern const gm_spec *const gm_tpl737bm31hf71o_s[];
extern const gm_tmpl gm_tpl74dmth5ruhtv;
extern const uint32_t gm_tpl74dmth5ruhtv_i[];
extern const gm_tmpl_piece gm_tpl74dmth5ruhtv_p[];
extern const gm_spec *const gm_tpl74dmth5ruhtv_s[];
extern const gm_spec *const gm_tpl75bcbum1ntsg_s[];
extern const gm_tmpl gm_tpl7avuc618ph2c;
extern const uint32_t gm_tpl7avuc618ph2c_i[];
extern const gm_tmpl_piece gm_tpl7avuc618ph2c_p[];
extern const gm_spec *const gm_tpl7avuc618ph2c_s[];
extern const gm_spec *const gm_tpl7da8g7lhjmr1_s[];
extern const gm_spec *const gm_tpl7eehu7c1eqka_s[];
extern const uint32_t gm_tpl7fidi6dd68n3_i[];
extern const gm_tmpl_piece gm_tpl7fidi6dd68n3_p[];
extern const gm_spec *const gm_tpl7fidi6dd68n3_s[];
extern const gm_tmpl gm_tpl7ll3166bkl17;
extern const uint32_t gm_tpl7ll3166bkl17_i[];
extern const gm_tmpl_piece gm_tpl7ll3166bkl17_p[];
extern const gm_spec *const gm_tpl7ll3166bkl17_s[];
extern const gm_tmpl gm_tpl7m8md9j81p2p;
extern const uint32_t gm_tpl7m8md9j81p2p_i[];
extern const gm_tmpl_piece gm_tpl7m8md9j81p2p_p[];
extern const gm_spec *const gm_tpl7m8md9j81p2p_s[];
extern const uint32_t gm_tpl7net9ifts13e_i[];
extern const gm_tmpl_piece gm_tpl7q5nkhpklqbs_p[];
extern const gm_spec *const gm_tpl7sqjangpsngf_s[];
extern const uint32_t gm_tpl7u908v0idbhi_i[];
extern const gm_tmpl_piece gm_tpl7vtkjsp2pa8b_p[];
extern const gm_tmpl gm_tpl81nh98hgo1rk;
extern const uint32_t gm_tpl81nh98hgo1rk_i[];
extern const gm_tmpl_piece gm_tpl81nh98hgo1rk_p[];
extern const gm_spec *const gm_tpl81nh98hgo1rk_s[];
extern const uint32_t gm_tpl83cs07slead4_i[];
extern const gm_spec *const gm_tpl8d08a3q8htau_s[];
extern const gm_tmpl gm_tpl8eifhruu514e;
extern const uint32_t gm_tpl8eifhruu514e_i[];
extern const gm_tmpl_piece gm_tpl8eifhruu514e_p[];
extern const gm_spec *const gm_tpl8eifhruu514e_s[];
extern const gm_tmpl gm_tpl8g9lchslmbjf;
extern const uint32_t gm_tpl8g9lchslmbjf_i[];
extern const gm_tmpl_piece gm_tpl8g9lchslmbjf_p[];
extern const gm_spec *const gm_tpl8g9lchslmbjf_s[];
extern const gm_spec *const gm_tpl8gtkip9ins8o_s[];
extern const gm_tmpl gm_tpl8ibqu193m6kd;
extern const uint32_t gm_tpl8ibqu193m6kd_i[];
extern const gm_tmpl_piece gm_tpl8ibqu193m6kd_p[];
extern const gm_spec *const gm_tpl8ibqu193m6kd_s[];
extern const gm_tmpl gm_tpl8mdj3nc4lpjv;
extern const uint32_t gm_tpl8mdj3nc4lpjv_i[];
extern const gm_tmpl_piece gm_tpl8mdj3nc4lpjv_p[];
extern const gm_spec *const gm_tpl8mdj3nc4lpjv_s[];
extern const gm_tmpl gm_tpl8nvimfep33sn;
extern const uint32_t gm_tpl8nvimfep33sn_i[];
extern const gm_tmpl_piece gm_tpl8nvimfep33sn_p[];
extern const gm_spec *const gm_tpl8nvimfep33sn_s[];
extern const uint32_t gm_tpl8ocve2bpsu72_i[];
extern const uint32_t gm_tpl8oih2eq1r49d_i[];
extern const gm_spec *const gm_tpl8v9uhia7uc1b_s[];
extern const gm_tmpl_piece gm_tpl91a2oiuc6ot7_p[];
extern const gm_spec *const gm_tpl9225uv77leci_s[];
extern const gm_tmpl_piece gm_tpl98etevndg0cj_p[];
extern const gm_tmpl gm_tpl9aakii48cq8t;
extern const uint32_t gm_tpl9aakii48cq8t_i[];
extern const gm_tmpl_piece gm_tpl9aakii48cq8t_p[];
extern const gm_spec *const gm_tpl9aakii48cq8t_s[];
extern const uint32_t gm_tpl9fn8oj7nnnsq_i[];
extern const gm_tmpl gm_tpl9ft3vu1e30uh;
extern const uint32_t gm_tpl9ft3vu1e30uh_i[];
extern const gm_tmpl_piece gm_tpl9ft3vu1e30uh_p[];
extern const gm_spec *const gm_tpl9ft3vu1e30uh_s[];
extern const gm_spec *const gm_tpl9ibjmfjq0iar_s[];
extern const gm_tmpl_piece gm_tpl9j9ok1j4nn18_p[];
extern const gm_tmpl gm_tpl9jr09voqi3gh;
extern const uint32_t gm_tpl9jr09voqi3gh_i[];
extern const gm_tmpl_piece gm_tpl9jr09voqi3gh_p[];
extern const gm_spec *const gm_tpl9jr09voqi3gh_s[];
extern const gm_tmpl_piece gm_tpl9l4fqsojrjsa_p[];
extern const gm_tmpl_piece gm_tpl9pelssvuodft_p[];
extern const uint32_t gm_tpl9q5j6bisf2fa_i[];
extern const uint32_t gm_tpla0a5a633lqve_i[];
extern const gm_tmpl gm_tpla0dc0a9b9i8b;
extern const uint32_t gm_tpla0dc0a9b9i8b_i[];
extern const gm_tmpl_piece gm_tpla0dc0a9b9i8b_p[];
extern const gm_spec *const gm_tpla0dc0a9b9i8b_s[];
extern const uint32_t gm_tpla0ldfomuin4r_i[];
extern const uint32_t gm_tpla40c8v3ugupi_i[];
extern const gm_spec *const gm_tpla6rojfclgc54_s[];
extern const gm_spec *const gm_tpla74als5inv2i_s[];
extern const gm_tmpl_piece gm_tpla9stdteeiicv_p[];
extern const gm_spec *const gm_tplad75mid9f0qe_s[];
extern const gm_tmpl gm_tplahe2bplk207i;
extern const uint32_t gm_tplahe2bplk207i_i[];
extern const gm_tmpl_piece gm_tplahe2bplk207i_p[];
extern const gm_spec *const gm_tplahe2bplk207i_s[];
extern const gm_spec *const gm_tplak3m2u7csc51_s[];
extern const gm_tmpl gm_tplalgvrfo85soq;
extern const uint32_t gm_tplalgvrfo85soq_i[];
extern const gm_tmpl_piece gm_tplalgvrfo85soq_p[];
extern const gm_spec *const gm_tplalgvrfo85soq_s[];
extern const gm_tmpl_piece gm_tplamm5t71udd8k_p[];
extern const uint32_t gm_tplanhmvcr622qo_i[];
extern const gm_tmpl_piece gm_tplaqps986okebj_p[];
extern const gm_spec *const gm_tplav4294nbj9c7_s[];
extern const gm_spec *const gm_tplb05kqqtmbu7v_s[];
extern const gm_spec *const gm_tplb4rog3tmrj9n_s[];
extern const gm_tmpl gm_tplb65vbfi8ip90;
extern const uint32_t gm_tplb65vbfi8ip90_i[];
extern const gm_tmpl_piece gm_tplb65vbfi8ip90_p[];
extern const gm_spec *const gm_tplb65vbfi8ip90_s[];
extern const gm_tmpl_piece gm_tplb86aokjj8d2b_p[];
extern const uint32_t gm_tplb9surs05k5po_i[];
extern const uint32_t gm_tplbaonrrpbr1uh_i[];
extern const gm_tmpl_piece gm_tplbbopfj3f21eb_p[];
extern const uint32_t gm_tplbds86ojmcoik_i[];
extern const uint32_t gm_tplbfelm46ug3ld_i[];
extern const gm_tmpl_piece gm_tplbgu1ah9e6d87_p[];
extern const gm_spec *const gm_tplbhr53qk9g6ch_s[];
extern const uint32_t gm_tplbk1k026jl879_i[];
extern const gm_spec *const gm_tplbk1k026jl879_s[];
extern const gm_spec *const gm_tplblrluopde8aq_s[];
extern const gm_tmpl gm_tplbn5t5stpvru2;
extern const uint32_t gm_tplbn5t5stpvru2_i[];
extern const gm_tmpl_piece gm_tplbn5t5stpvru2_p[];
extern const gm_spec *const gm_tplbn5t5stpvru2_s[];
extern const gm_tmpl_piece gm_tplbnt4jnaihcvu_p[];
extern const gm_tmpl_piece gm_tplbntf5vbeo67s_p[];
extern const gm_tmpl_piece gm_tplbntllbe37f81_p[];
extern const uint32_t gm_tplbo9rmalpf2vj_i[];
extern const gm_tmpl gm_tplbp75knfmjbql;
extern const uint32_t gm_tplbp75knfmjbql_i[];
extern const gm_tmpl_piece gm_tplbp75knfmjbql_p[];
extern const gm_spec *const gm_tplbp75knfmjbql_s[];
extern const gm_tmpl gm_tplc8kkdoja48ii;
extern const uint32_t gm_tplc8kkdoja48ii_i[];
extern const gm_tmpl_piece gm_tplc8kkdoja48ii_p[];
extern const gm_spec *const gm_tplc8kkdoja48ii_s[];
extern const gm_tmpl gm_tplc90dj04km0n5;
extern const uint32_t gm_tplc90dj04km0n5_i[];
extern const gm_tmpl_piece gm_tplc90dj04km0n5_p[];
extern const gm_spec *const gm_tplc90dj04km0n5_s[];
extern const gm_tmpl gm_tplca6pmroagoou;
extern const uint32_t gm_tplca6pmroagoou_i[];
extern const gm_tmpl_piece gm_tplca6pmroagoou_p[];
extern const gm_spec *const gm_tplca6pmroagoou_s[];
extern const uint32_t gm_tplcb5rgmp3lpr2_i[];
extern const gm_tmpl_piece gm_tplccs2j0kgin1q_p[];
extern const gm_tmpl_piece gm_tplcd6nl7u265qf_p[];
extern const uint32_t gm_tplcds7lgoqlsvc_i[];
extern const gm_tmpl_piece gm_tplcilp3mvhfo4n_p[];
extern const gm_spec *const gm_tplcmg4ao6sfu3m_s[];
extern const gm_tmpl gm_tplcn6kjl2krl42;
extern const uint32_t gm_tplcn6kjl2krl42_i[];
extern const gm_tmpl_piece gm_tplcn6kjl2krl42_p[];
extern const gm_spec *const gm_tplcn6kjl2krl42_s[];
extern const uint32_t gm_tplcoet0p57pg4s_i[];
extern const gm_tmpl gm_tplcpt7hf5iscqd;
extern const uint32_t gm_tplcpt7hf5iscqd_i[];
extern const gm_tmpl_piece gm_tplcpt7hf5iscqd_p[];
extern const gm_spec *const gm_tplcpt7hf5iscqd_s[];
extern const gm_tmpl gm_tplcre592qvlrqu;
extern const uint32_t gm_tplcre592qvlrqu_i[];
extern const gm_tmpl_piece gm_tplcre592qvlrqu_p[];
extern const gm_spec *const gm_tplcre592qvlrqu_s[];
extern const gm_spec *const gm_tplcs33nfcb37s3_s[];
extern const uint32_t gm_tplcs4vcik4uqk1_i[];
extern const gm_spec *const gm_tplcs4vcik4uqk1_s[];
extern const gm_tmpl_piece gm_tplcu2s09ea4ipp_p[];
extern const gm_tmpl_piece gm_tplcu4ld9ff7fqv_p[];
extern const gm_spec *const gm_tpld0t14m1fld0p_s[];
extern const uint32_t gm_tpld1ficc6ikf1e_i[];
extern const gm_spec *const gm_tpld1ficc6ikf1e_s[];
extern const gm_spec *const gm_tpld8p6jllbv5ar_s[];
extern const uint32_t gm_tpldfm52le63mtn_i[];
extern const gm_tmpl_piece gm_tpldg1m204qb08c_p[];
extern const uint32_t gm_tpldj14c3jgvlnb_i[];
extern const uint32_t gm_tpldm0f92v61rgi_i[];
extern const gm_spec *const gm_tpldm0f92v61rgi_s[];
extern const gm_tmpl gm_tpldpt1hqga90r2;
extern const uint32_t gm_tpldpt1hqga90r2_i[];
extern const gm_tmpl_piece gm_tpldpt1hqga90r2_p[];
extern const gm_spec *const gm_tpldpt1hqga90r2_s[];
extern const gm_tmpl_piece gm_tpldqr3c69jgnqi_p[];
extern const gm_tmpl gm_tplds37t0q7le95;
extern const uint32_t gm_tplds37t0q7le95_i[];
extern const gm_tmpl_piece gm_tplds37t0q7le95_p[];
extern const gm_spec *const gm_tplds37t0q7le95_s[];
extern const gm_tmpl_piece gm_tpldtv4ooqtkvgm_p[];
extern const uint32_t gm_tpldu1003b7br77_i[];
extern const gm_spec *const gm_tpldu1003b7br77_s[];
extern const gm_spec *const gm_tpldumo4kdlpj8p_s[];
extern const gm_spec *const gm_tpldvhfe50cnb69_s[];
extern const gm_tmpl_piece gm_tple23ed5kepfqi_p[];
extern const uint32_t gm_tple4r0jrrru5m7_i[];
extern const gm_spec *const gm_tple4tgekhme8ch_s[];
extern const uint32_t gm_tple68gu1adcjq9_i[];
extern const gm_tmpl_piece gm_tple7l1inipu3bb_p[];
extern const gm_spec *const gm_tplearne4k3u61l_s[];
extern const uint32_t gm_tpleie0q8nvjqch_i[];
extern const gm_spec *const gm_tpleiji4s5drk3o_s[];
extern const uint32_t gm_tplellk9btkq1f2_i[];
extern const gm_tmpl gm_tples1m1m9iv6b0;
extern const uint32_t gm_tples1m1m9iv6b0_i[];
extern const gm_tmpl_piece gm_tples1m1m9iv6b0_p[];
extern const gm_spec *const gm_tples1m1m9iv6b0_s[];
extern const gm_tmpl gm_tplf13m40qk0qd0;
extern const uint32_t gm_tplf13m40qk0qd0_i[];
extern const gm_tmpl_piece gm_tplf13m40qk0qd0_p[];
extern const gm_spec *const gm_tplf13m40qk0qd0_s[];
extern const uint32_t gm_tplf2fho9tvid0p_i[];
extern const gm_spec *const gm_tplf2fho9tvid0p_s[];
extern const gm_tmpl gm_tplf4oacobin5qk;
extern const uint32_t gm_tplf4oacobin5qk_i[];
extern const gm_tmpl_piece gm_tplf4oacobin5qk_p[];
extern const gm_spec *const gm_tplf4oacobin5qk_s[];
extern const uint32_t gm_tplf6hbp7abojsd_i[];
extern const gm_spec *const gm_tplf6hbp7abojsd_s[];
extern const gm_tmpl gm_tplf96v1giopohr;
extern const uint32_t gm_tplf96v1giopohr_i[];
extern const gm_tmpl_piece gm_tplf96v1giopohr_p[];
extern const gm_spec *const gm_tplf96v1giopohr_s[];
extern const gm_spec *const gm_tplfb67h0nat3pe_s[];
extern const gm_tmpl_piece gm_tplfe53mjoakni4_p[];
extern const gm_tmpl_piece gm_tplfm1jmgsrn2ua_p[];
extern const gm_tmpl gm_tplfqk35ejq39la;
extern const uint32_t gm_tplfqk35ejq39la_i[];
extern const gm_tmpl_piece gm_tplfqk35ejq39la_p[];
extern const gm_spec *const gm_tplfqk35ejq39la_s[];
extern const gm_tmpl_piece gm_tplft0gl34gb7ed_p[];
extern const gm_tmpl gm_tplg21ilonldhva;
extern const uint32_t gm_tplg21ilonldhva_i[];
extern const gm_tmpl_piece gm_tplg21ilonldhva_p[];
extern const gm_spec *const gm_tplg21ilonldhva_s[];
extern const gm_tmpl_piece gm_tplg4866gcgr837_p[];
extern const gm_tmpl_piece gm_tplg4k0uitmfhf0_p[];
extern const gm_tmpl_piece gm_tplg7ta3eq2mntt_p[];
extern const uint32_t gm_tplgan4klju39em_i[];
extern const gm_spec *const gm_tplgeqcgpvi6n7p_s[];
extern const gm_tmpl_piece gm_tplgfhhtcka09o4_p[];
extern const uint32_t gm_tplggs57b0p2or4_i[];
extern const gm_tmpl_piece gm_tplgjeridtvkml4_p[];
extern const uint32_t gm_tplgp15dehsbtkk_i[];
extern const gm_tmpl_piece gm_tplgqohfqetaph7_p[];
extern const gm_tmpl gm_tplgqr018o660ue;
extern const uint32_t gm_tplgqr018o660ue_i[];
extern const gm_tmpl_piece gm_tplgqr018o660ue_p[];
extern const gm_spec *const gm_tplgqr018o660ue_s[];
extern const gm_tmpl_piece gm_tplgs2l60s65hm3_p[];
extern const gm_tmpl_piece gm_tplgt6vkfjdh8cd_p[];
extern const gm_spec *const gm_tplh0qrll9idrlf_s[];
extern const gm_tmpl_piece gm_tplh2em7r1dmffm_p[];
extern const gm_spec *const gm_tplh2sse9mocm92_s[];
extern const gm_tmpl gm_tplh7ffbsfnitkh;
extern const uint32_t gm_tplh7ffbsfnitkh_i[];
extern const gm_tmpl_piece gm_tplh7ffbsfnitkh_p[];
extern const gm_spec *const gm_tplh7ffbsfnitkh_s[];
extern const uint32_t gm_tplh8soes50a6ps_i[];
extern const uint32_t gm_tplhatoh83mi4is_i[];
extern const uint32_t gm_tplhdb29uo8rm6j_i[];
extern const gm_tmpl gm_tplhghj93ore8u2;
extern const uint32_t gm_tplhghj93ore8u2_i[];
extern const gm_tmpl_piece gm_tplhghj93ore8u2_p[];
extern const gm_spec *const gm_tplhghj93ore8u2_s[];
extern const gm_spec *const gm_tplhhuh415jqli4_s[];
extern const uint32_t gm_tplhl4q6p2b5f92_i[];
extern const gm_tmpl gm_tplhn9hprqs819d;
extern const uint32_t gm_tplhn9hprqs819d_i[];
extern const gm_tmpl_piece gm_tplhn9hprqs819d_p[];
extern const gm_spec *const gm_tplhn9hprqs819d_s[];
extern const gm_tmpl gm_tplhonv8g349dv9;
extern const uint32_t gm_tplhonv8g349dv9_i[];
extern const gm_tmpl_piece gm_tplhonv8g349dv9_p[];
extern const gm_spec *const gm_tplhonv8g349dv9_s[];
extern const gm_spec *const gm_tplhp4k6h527j3k_s[];
extern const gm_tmpl gm_tplhr052mejl71h;
extern const uint32_t gm_tplhr052mejl71h_i[];
extern const gm_tmpl_piece gm_tplhr052mejl71h_p[];
extern const gm_spec *const gm_tplhr052mejl71h_s[];
extern const uint32_t gm_tplhs7ofk4c8qgg_i[];
extern const gm_tmpl gm_tpli0tmonaamd45;
extern const uint32_t gm_tpli0tmonaamd45_i[];
extern const gm_tmpl_piece gm_tpli0tmonaamd45_p[];
extern const gm_spec *const gm_tpli0tmonaamd45_s[];
extern const gm_spec *const gm_tpli2vu74n9ss6f_s[];
extern const gm_spec *const gm_tpli4rfoi75onhj_s[];
extern const gm_tmpl gm_tplibfhnj0illo7;
extern const uint32_t gm_tplibfhnj0illo7_i[];
extern const gm_tmpl_piece gm_tplibfhnj0illo7_p[];
extern const gm_spec *const gm_tplibfhnj0illo7_s[];
extern const gm_spec *const gm_tplie81jau63n6g_s[];
extern const uint32_t gm_tpliiq04jggp7ha_i[];
extern const gm_spec *const gm_tplim7pg0q4u4tg_s[];
extern const uint32_t gm_tpliq0iop4ulk1g_i[];
extern const uint32_t gm_tpliq8p2spcvq06_i[];
extern const gm_tmpl gm_tpliufjdlri3svp;
extern const uint32_t gm_tpliufjdlri3svp_i[];
extern const gm_tmpl_piece gm_tpliufjdlri3svp_p[];
extern const gm_spec *const gm_tpliufjdlri3svp_s[];
extern const gm_spec *const gm_tplj6cku46nvkj5_s[];
extern const gm_tmpl_piece gm_tplj6ss1j7sgouf_p[];
extern const uint32_t gm_tplj7a4hf9tva3v_i[];
extern const uint32_t gm_tplj7j0vuugbh2u_i[];
extern const gm_tmpl gm_tplj92mk62u70db;
extern const uint32_t gm_tplj92mk62u70db_i[];
extern const gm_tmpl_piece gm_tplj92mk62u70db_p[];
extern const gm_spec *const gm_tplj92mk62u70db_s[];
extern const uint32_t gm_tplj9vh1qm5m031_i[];
extern const gm_tmpl_piece gm_tplj9vh1qm5m031_p[];
extern const gm_tmpl gm_tplja7aur1oiv70;
extern const uint32_t gm_tplja7aur1oiv70_i[];
extern const gm_tmpl_piece gm_tplja7aur1oiv70_p[];
extern const gm_spec *const gm_tplja7aur1oiv70_s[];
extern const uint32_t gm_tpljbco1er3agg5_i[];
extern const gm_tmpl gm_tpljcso3h5g4o29;
extern const uint32_t gm_tpljcso3h5g4o29_i[];
extern const gm_tmpl_piece gm_tpljcso3h5g4o29_p[];
extern const gm_spec *const gm_tpljcso3h5g4o29_s[];
extern const gm_tmpl gm_tpljicvo0ni8aba;
extern const uint32_t gm_tpljicvo0ni8aba_i[];
extern const gm_tmpl_piece gm_tpljicvo0ni8aba_p[];
extern const gm_spec *const gm_tpljicvo0ni8aba_s[];
extern const gm_tmpl_piece gm_tpljkkf2k2jrgrk_p[];
extern const gm_tmpl gm_tpljp2husef3b2l;
extern const uint32_t gm_tpljp2husef3b2l_i[];
extern const gm_tmpl_piece gm_tpljp2husef3b2l_p[];
extern const gm_spec *const gm_tpljp2husef3b2l_s[];
extern const uint32_t gm_tpljpjg7sv41er0_i[];
extern const gm_tmpl gm_tpljs50k2mcuqeo;
extern const uint32_t gm_tpljs50k2mcuqeo_i[];
extern const gm_tmpl_piece gm_tpljs50k2mcuqeo_p[];
extern const gm_spec *const gm_tpljs50k2mcuqeo_s[];
extern const uint32_t gm_tpljtaapes6rh2u_i[];
extern const gm_tmpl gm_tpljubfenqh4454;
extern const uint32_t gm_tpljubfenqh4454_i[];
extern const gm_tmpl_piece gm_tpljubfenqh4454_p[];
extern const gm_spec *const gm_tpljubfenqh4454_s[];
extern const gm_tmpl gm_tplk0jab62rgl3v;
extern const uint32_t gm_tplk0jab62rgl3v_i[];
extern const gm_tmpl_piece gm_tplk0jab62rgl3v_p[];
extern const gm_spec *const gm_tplk0jab62rgl3v_s[];
extern const gm_tmpl gm_tplk1botso018is;
extern const uint32_t gm_tplk1botso018is_i[];
extern const gm_tmpl_piece gm_tplk1botso018is_p[];
extern const gm_spec *const gm_tplk1botso018is_s[];
extern const gm_tmpl_piece gm_tplk27ieg1b14ol_p[];
extern const gm_spec *const gm_tplk34ojqiaho84_s[];
extern const gm_tmpl_piece gm_tplk51k04l6756s_p[];
extern const gm_spec *const gm_tplk6g6bjh5rkat_s[];
extern const gm_spec *const gm_tplk7f3hoqrengc_s[];
extern const gm_spec *const gm_tplk7hjamhd5jcl_s[];
extern const gm_tmpl gm_tplkjc5mpc5i80h;
extern const uint32_t gm_tplkjc5mpc5i80h_i[];
extern const gm_tmpl_piece gm_tplkjc5mpc5i80h_p[];
extern const gm_spec *const gm_tplkjc5mpc5i80h_s[];
extern const gm_tmpl_piece gm_tplkjh7li83dd9g_p[];
extern const gm_tmpl_piece gm_tplkkvn546crm4n_p[];
extern const gm_spec *const gm_tplkr4062p8a8bi_s[];
extern const uint32_t gm_tplkte26oe5429d_i[];
extern const gm_tmpl gm_tplkucr7969socr;
extern const uint32_t gm_tplkucr7969socr_i[];
extern const gm_tmpl_piece gm_tplkucr7969socr_p[];
extern const gm_spec *const gm_tplkucr7969socr_s[];
extern const gm_tmpl_piece gm_tpll0miub09aaq7_p[];
extern const gm_spec *const gm_tpll0miub09aaq7_s[];
extern const gm_tmpl_piece gm_tpll408251sp58f_p[];
extern const gm_spec *const gm_tpll60ng9eo3ai8_s[];
extern const uint32_t gm_tpll6jntfkrhtt4_i[];
extern const gm_tmpl_piece gm_tpll6pilv9krmhr_p[];
extern const gm_tmpl gm_tpll6udkhd3c609;
extern const uint32_t gm_tpll6udkhd3c609_i[];
extern const gm_tmpl_piece gm_tpll6udkhd3c609_p[];
extern const gm_spec *const gm_tpll6udkhd3c609_s[];
extern const uint32_t gm_tpll738pfnpjq8c_i[];
extern const gm_tmpl_piece gm_tpll8q455cp9mhi_p[];
extern const uint32_t gm_tpllaqikqjbb69k_i[];
extern const uint32_t gm_tpllbgi055uoiek_i[];
extern const gm_spec *const gm_tpllbu1ke0v3v7a_s[];
extern const gm_spec *const gm_tpllcp8fo2sqc1r_s[];
extern const uint32_t gm_tplld9ec28u7qtd_i[];
extern const gm_spec *const gm_tpllg65m2i6jvjk_s[];
extern const gm_tmpl gm_tpllhakq7glhf9r;
extern const uint32_t gm_tpllhakq7glhf9r_i[];
extern const gm_tmpl_piece gm_tpllhakq7glhf9r_p[];
extern const gm_spec *const gm_tpllhakq7glhf9r_s[];
extern const gm_spec *const gm_tplli6rlvq5vnvb_s[];
extern const gm_tmpl_piece gm_tplliui9i6kojq8_p[];
extern const uint32_t gm_tpllm39516ci1mu_i[];
extern const uint32_t gm_tpllmofqkiu75lh_i[];
extern const gm_tmpl_piece gm_tpllmofqkiu75lh_p[];
extern const gm_tmpl gm_tpllpopiint29pt;
extern const uint32_t gm_tpllpopiint29pt_i[];
extern const gm_tmpl_piece gm_tpllpopiint29pt_p[];
extern const gm_spec *const gm_tpllpopiint29pt_s[];
extern const gm_tmpl_piece gm_tplls1lesito750_p[];
extern const uint32_t gm_tpllsre3itruefn_i[];
extern const gm_tmpl gm_tplm02t0g7r3hdp;
extern const uint32_t gm_tplm02t0g7r3hdp_i[];
extern const gm_tmpl_piece gm_tplm02t0g7r3hdp_p[];
extern const gm_spec *const gm_tplm02t0g7r3hdp_s[];
extern const gm_tmpl gm_tplm4g02ceml4qq;
extern const uint32_t gm_tplm4g02ceml4qq_i[];
extern const gm_tmpl_piece gm_tplm4g02ceml4qq_p[];
extern const gm_spec *const gm_tplm4g02ceml4qq_s[];
extern const uint32_t gm_tplm6g8a9odsasi_i[];
extern const gm_tmpl gm_tplm6qp3tlbq28j;
extern const uint32_t gm_tplm6qp3tlbq28j_i[];
extern const gm_tmpl_piece gm_tplm6qp3tlbq28j_p[];
extern const gm_spec *const gm_tplm6qp3tlbq28j_s[];
extern const gm_tmpl gm_tplm8j5ofcfkkns;
extern const uint32_t gm_tplm8j5ofcfkkns_i[];
extern const gm_tmpl_piece gm_tplm8j5ofcfkkns_p[];
extern const gm_spec *const gm_tplm8j5ofcfkkns_s[];
extern const uint32_t gm_tplmekan10d5buf_i[];
extern const gm_spec *const gm_tplmf3sceb1v6sh_s[];
extern const uint32_t gm_tplmk3amvcsk2gu_i[];
extern const gm_spec *const gm_tplmn77qas0g7s4_s[];
extern const gm_tmpl gm_tplmo1fik79j6ea;
extern const uint32_t gm_tplmo1fik79j6ea_i[];
extern const gm_tmpl_piece gm_tplmo1fik79j6ea_p[];
extern const gm_spec *const gm_tplmo1fik79j6ea_s[];
extern const gm_tmpl_piece gm_tplmr0a02ecbaom_p[];
extern const gm_spec *const gm_tplmr0a02ecbaom_s[];
extern const gm_tmpl_piece gm_tplmsb1klg4n6ap_p[];
extern const gm_tmpl gm_tplmsd0sfgf2v66;
extern const uint32_t gm_tplmsd0sfgf2v66_i[];
extern const gm_tmpl_piece gm_tplmsd0sfgf2v66_p[];
extern const gm_spec *const gm_tplmsd0sfgf2v66_s[];
extern const gm_spec *const gm_tplmt4a97qd5cta_s[];
extern const gm_tmpl_piece gm_tplmtbqa0nc7h18_p[];
extern const gm_tmpl_piece gm_tplmvdorhbvm2qt_p[];
extern const gm_tmpl gm_tpln1v8trj6qtuv;
extern const uint32_t gm_tpln1v8trj6qtuv_i[];
extern const gm_tmpl_piece gm_tpln1v8trj6qtuv_p[];
extern const gm_spec *const gm_tpln1v8trj6qtuv_s[];
extern const uint32_t gm_tpln3oiikkmeckc_i[];
extern const gm_tmpl gm_tpln4t9g9do4qg7;
extern const uint32_t gm_tpln4t9g9do4qg7_i[];
extern const gm_tmpl_piece gm_tpln4t9g9do4qg7_p[];
extern const gm_spec *const gm_tpln4t9g9do4qg7_s[];
extern const uint32_t gm_tpln6vfieiab6l5_i[];
extern const gm_tmpl_piece gm_tpln6vfieiab6l5_p[];
extern const gm_tmpl_piece gm_tpln8ual3f7nvfq_p[];
extern const gm_tmpl gm_tplncm14tpa4cdg;
extern const uint32_t gm_tplncm14tpa4cdg_i[];
extern const gm_tmpl_piece gm_tplncm14tpa4cdg_p[];
extern const gm_spec *const gm_tplncm14tpa4cdg_s[];
extern const uint32_t gm_tplneb8585d50a4_i[];
extern const uint32_t gm_tplnf26gla7mdtp_i[];
extern const uint32_t gm_tplnh359qrng71h_i[];
extern const gm_spec *const gm_tplnitaca1dp5li_s[];
extern const gm_tmpl gm_tplnmm43n0jmcod;
extern const uint32_t gm_tplnmm43n0jmcod_i[];
extern const gm_tmpl_piece gm_tplnmm43n0jmcod_p[];
extern const gm_spec *const gm_tplnmm43n0jmcod_s[];
extern const gm_spec *const gm_tplnnqg0hvtcqac_s[];
extern const gm_spec *const gm_tplnqad0r40bfej_s[];
extern const gm_tmpl gm_tplnr3ridveqobn;
extern const uint32_t gm_tplnr3ridveqobn_i[];
extern const gm_tmpl_piece gm_tplnr3ridveqobn_p[];
extern const gm_spec *const gm_tplnr3ridveqobn_s[];
extern const gm_tmpl gm_tplnr9pmjldkl35;
extern const uint32_t gm_tplnr9pmjldkl35_i[];
extern const gm_tmpl_piece gm_tplnr9pmjldkl35_p[];
extern const gm_spec *const gm_tplnr9pmjldkl35_s[];
extern const gm_tmpl gm_tplo0mu7g2i23e8;
extern const uint32_t gm_tplo0mu7g2i23e8_i[];
extern const gm_tmpl_piece gm_tplo0mu7g2i23e8_p[];
extern const gm_spec *const gm_tplo0mu7g2i23e8_s[];
extern const gm_tmpl gm_tplo2fstigc8bcf;
extern const uint32_t gm_tplo2fstigc8bcf_i[];
extern const gm_tmpl_piece gm_tplo2fstigc8bcf_p[];
extern const gm_spec *const gm_tplo2fstigc8bcf_s[];
extern const gm_tmpl_piece gm_tplo2tal1e749if_p[];
extern const gm_tmpl gm_tplo4mr4l55q97r;
extern const uint32_t gm_tplo4mr4l55q97r_i[];
extern const gm_tmpl_piece gm_tplo4mr4l55q97r_p[];
extern const gm_spec *const gm_tplo4mr4l55q97r_s[];
extern const gm_tmpl_piece gm_tplo86vjskljqn2_p[];
extern const uint32_t gm_tplodlbfsp8tfu3_i[];
extern const gm_spec *const gm_tplog5nd1gr7f5k_s[];
extern const gm_tmpl gm_tplogtdrvl783rp;
extern const uint32_t gm_tplogtdrvl783rp_i[];
extern const gm_tmpl_piece gm_tplogtdrvl783rp_p[];
extern const gm_spec *const gm_tplogtdrvl783rp_s[];
extern const gm_tmpl gm_tploh8l9phm91d3;
extern const uint32_t gm_tploh8l9phm91d3_i[];
extern const gm_tmpl_piece gm_tploh8l9phm91d3_p[];
extern const gm_spec *const gm_tploh8l9phm91d3_s[];
extern const uint32_t gm_tploi209478dqb1_i[];
extern const gm_tmpl gm_tploik9nhlf98dm;
extern const uint32_t gm_tploik9nhlf98dm_i[];
extern const gm_tmpl_piece gm_tploik9nhlf98dm_p[];
extern const gm_spec *const gm_tploik9nhlf98dm_s[];
extern const gm_tmpl_piece gm_tplokoueqaolfmt_p[];
extern const gm_spec *const gm_tplomf18g3j9if3_s[];
extern const uint32_t gm_tplooqfb0umhrq0_i[];
extern const gm_tmpl gm_tplopmhgmch9jsj;
extern const uint32_t gm_tplopmhgmch9jsj_i[];
extern const gm_tmpl_piece gm_tplopmhgmch9jsj_p[];
extern const gm_spec *const gm_tplopmhgmch9jsj_s[];
extern const gm_tmpl_piece gm_tplos5garngkrde_p[];
extern const gm_spec *const gm_tplotas2madniqp_s[];
extern const gm_tmpl gm_tplp0abp7005sqm;
extern const uint32_t gm_tplp0abp7005sqm_i[];
extern const gm_tmpl_piece gm_tplp0abp7005sqm_p[];
extern const gm_spec *const gm_tplp0abp7005sqm_s[];
extern const uint32_t gm_tplp3rnngb19vkd_i[];
extern const gm_tmpl_piece gm_tplp3rnngb19vkd_p[];
extern const gm_tmpl_piece gm_tplp5vf6lb9j092_p[];
extern const gm_tmpl gm_tplp6jg18c6b0t9;
extern const uint32_t gm_tplp6jg18c6b0t9_i[];
extern const gm_tmpl_piece gm_tplp6jg18c6b0t9_p[];
extern const gm_spec *const gm_tplp6jg18c6b0t9_s[];
extern const gm_tmpl_piece gm_tplp72dgv8cvduk_p[];
extern const uint32_t gm_tplp7r8om0fn81o_i[];
extern const gm_spec *const gm_tplp7srseh4nakh_s[];
extern const gm_tmpl gm_tplp8bm1idobgcj;
extern const uint32_t gm_tplp8bm1idobgcj_i[];
extern const gm_tmpl_piece gm_tplp8bm1idobgcj_p[];
extern const gm_spec *const gm_tplp8bm1idobgcj_s[];
extern const gm_tmpl gm_tplpfv6kueslks8;
extern const uint32_t gm_tplpfv6kueslks8_i[];
extern const gm_tmpl_piece gm_tplpfv6kueslks8_p[];
extern const gm_spec *const gm_tplpfv6kueslks8_s[];
extern const uint32_t gm_tplpj1vfgivuj13_i[];
extern const gm_spec *const gm_tplpkv0id9984vo_s[];
extern const gm_spec *const gm_tplplkqcb01ocrd_s[];
extern const gm_tmpl_piece gm_tplpog54do9oh2a_p[];
extern const gm_tmpl gm_tplpqhpj0im1h7j;
extern const uint32_t gm_tplpqhpj0im1h7j_i[];
extern const gm_tmpl_piece gm_tplpqhpj0im1h7j_p[];
extern const gm_spec *const gm_tplpqhpj0im1h7j_s[];
extern const gm_tmpl_piece gm_tplpr87249imr2e_p[];
extern const gm_tmpl gm_tplprl3f63vi5u6;
extern const uint32_t gm_tplprl3f63vi5u6_i[];
extern const gm_tmpl_piece gm_tplprl3f63vi5u6_p[];
extern const gm_spec *const gm_tplprl3f63vi5u6_s[];
extern const gm_spec *const gm_tplpsmnsqmt7n3e_s[];
extern const uint32_t gm_tplptgaia3s19c9_i[];
extern const uint32_t gm_tplpvh6srii84sj_i[];
extern const uint32_t gm_tplq0mvos8lisnf_i[];
extern const uint32_t gm_tplq0stkp3a31gd_i[];
extern const gm_tmpl_piece gm_tplq11vafeh61qd_p[];
extern const gm_spec *const gm_tplq12pt4e53uj3_s[];
extern const gm_tmpl_piece gm_tplq2jm9n7vekeo_p[];
extern const gm_spec *const gm_tplq85e99v067d0_s[];
extern const gm_tmpl_piece gm_tplqbbmojia0cmf_p[];
extern const uint32_t gm_tplqbm80mnhskta_i[];
extern const gm_tmpl_piece gm_tplqfd6psgbs9nh_p[];
extern const uint32_t gm_tplqfu63ajpo70a_i[];
extern const gm_tmpl_piece gm_tplqfu63ajpo70a_p[];
extern const gm_tmpl gm_tplqijsf4gm2gj7;
extern const uint32_t gm_tplqijsf4gm2gj7_i[];
extern const gm_tmpl_piece gm_tplqijsf4gm2gj7_p[];
extern const gm_spec *const gm_tplqijsf4gm2gj7_s[];
extern const gm_tmpl gm_tplqipe054or34v;
extern const uint32_t gm_tplqipe054or34v_i[];
extern const gm_tmpl_piece gm_tplqipe054or34v_p[];
extern const gm_spec *const gm_tplqipe054or34v_s[];
extern const uint32_t gm_tplqjfk6t5rn06e_i[];
extern const gm_tmpl gm_tplqk3ejs6j0ne5;
extern const uint32_t gm_tplqk3ejs6j0ne5_i[];
extern const gm_tmpl_piece gm_tplqk3ejs6j0ne5_p[];
extern const gm_spec *const gm_tplqk3ejs6j0ne5_s[];
extern const gm_tmpl gm_tplqm5shuhajt4a;
extern const uint32_t gm_tplqm5shuhajt4a_i[];
extern const gm_tmpl_piece gm_tplqm5shuhajt4a_p[];
extern const gm_spec *const gm_tplqm5shuhajt4a_s[];
extern const uint32_t gm_tplqnau1elkkogs_i[];
extern const gm_tmpl_piece gm_tplqnufra7h2p1s_p[];
extern const gm_spec *const gm_tplqp3jlt332oq5_s[];
extern const uint32_t gm_tplqug1td3hpetg_i[];
extern const gm_tmpl_piece gm_tplr1if0cs3oolt_p[];
extern const gm_tmpl gm_tplr2r8ntvc497l;
extern const uint32_t gm_tplr2r8ntvc497l_i[];
extern const gm_tmpl_piece gm_tplr2r8ntvc497l_p[];
extern const gm_spec *const gm_tplr2r8ntvc497l_s[];
extern const gm_tmpl_piece gm_tplr2tuff1mvdst_p[];
extern const gm_tmpl gm_tplr658bpp0dnar;
extern const uint32_t gm_tplr658bpp0dnar_i[];
extern const gm_tmpl_piece gm_tplr658bpp0dnar_p[];
extern const gm_spec *const gm_tplr658bpp0dnar_s[];
extern const gm_spec *const gm_tplr869c1s382eh_s[];
extern const uint32_t gm_tplr9mrmvfj4528_i[];
extern const gm_spec *const gm_tplrgtnfea81qcj_s[];
extern const gm_tmpl gm_tplrh70572i8ko0;
extern const uint32_t gm_tplrh70572i8ko0_i[];
extern const gm_tmpl_piece gm_tplrh70572i8ko0_p[];
extern const gm_spec *const gm_tplrh70572i8ko0_s[];
extern const gm_spec *const gm_tplrhbup8oj2moh_s[];
extern const gm_tmpl_piece gm_tplrivm1rlf1ps3_p[];
extern const gm_spec *const gm_tplrkvt0j8tqlqg_s[];
extern const uint32_t gm_tplrlqq48dtu7p5_i[];
extern const gm_spec *const gm_tplrmkc8hrdtbfh_s[];
extern const gm_tmpl_piece gm_tplrp7ukmgscavj_p[];
extern const gm_tmpl gm_tpls19nuda8st36;
extern const uint32_t gm_tpls19nuda8st36_i[];
extern const gm_tmpl_piece gm_tpls19nuda8st36_p[];
extern const gm_spec *const gm_tpls19nuda8st36_s[];
extern const gm_tmpl_piece gm_tpls2fio2pf4rdq_p[];
extern const gm_tmpl_piece gm_tpls3402qmr7otb_p[];
extern const gm_spec *const gm_tpls3402qmr7otb_s[];
extern const gm_tmpl gm_tpls4ecclriepmb;
extern const uint32_t gm_tpls4ecclriepmb_i[];
extern const gm_tmpl_piece gm_tpls4ecclriepmb_p[];
extern const gm_spec *const gm_tpls4ecclriepmb_s[];
extern const gm_tmpl gm_tpls6dj3unub5ff;
extern const uint32_t gm_tpls6dj3unub5ff_i[];
extern const gm_tmpl_piece gm_tpls6dj3unub5ff_p[];
extern const gm_spec *const gm_tpls6dj3unub5ff_s[];
extern const gm_tmpl gm_tpls8abg4ls1vh6;
extern const uint32_t gm_tpls8abg4ls1vh6_i[];
extern const gm_tmpl_piece gm_tpls8abg4ls1vh6_p[];
extern const gm_spec *const gm_tpls8abg4ls1vh6_s[];
extern const gm_tmpl gm_tplsa4s74k8e6ci;
extern const uint32_t gm_tplsa4s74k8e6ci_i[];
extern const gm_tmpl_piece gm_tplsa4s74k8e6ci_p[];
extern const gm_spec *const gm_tplsa4s74k8e6ci_s[];
extern const uint32_t gm_tplsbup40nbd6sp_i[];
extern const gm_spec *const gm_tplsgc0lnghs9b6_s[];
extern const gm_spec *const gm_tplsh15opdodgmp_s[];
extern const gm_tmpl_piece gm_tplso4fjesdi372_p[];
extern const gm_spec *const gm_tplsrmv18emggok_s[];
extern const gm_spec *const gm_tplstvathjp5opl_s[];
extern const gm_tmpl gm_tplsvom444tkjq2;
extern const uint32_t gm_tplsvom444tkjq2_i[];
extern const gm_tmpl_piece gm_tplsvom444tkjq2_p[];
extern const gm_spec *const gm_tplsvom444tkjq2_s[];
extern const gm_tmpl_piece gm_tplt1i3tc7bfdhf_p[];
extern const gm_tmpl gm_tplt1si3io9mdpe;
extern const uint32_t gm_tplt1si3io9mdpe_i[];
extern const gm_tmpl_piece gm_tplt1si3io9mdpe_p[];
extern const gm_spec *const gm_tplt1si3io9mdpe_s[];
extern const gm_tmpl gm_tplt2f11tnnmi9m;
extern const uint32_t gm_tplt2f11tnnmi9m_i[];
extern const gm_tmpl_piece gm_tplt2f11tnnmi9m_p[];
extern const gm_spec *const gm_tplt2f11tnnmi9m_s[];
extern const gm_tmpl_piece gm_tplt392n8hqfhn9_p[];
extern const gm_tmpl_piece gm_tplt524tdio8698_p[];
extern const gm_spec *const gm_tplt524tdio8698_s[];
extern const gm_tmpl_piece gm_tplt56hco5v1mvf_p[];
extern const gm_tmpl gm_tplt9o3qfo5dqct;
extern const uint32_t gm_tplt9o3qfo5dqct_i[];
extern const gm_tmpl_piece gm_tplt9o3qfo5dqct_p[];
extern const gm_spec *const gm_tplt9o3qfo5dqct_s[];
extern const uint32_t gm_tpltdoamgi2k9f9_i[];
extern const gm_spec *const gm_tplthb0oue219bq_s[];
extern const gm_tmpl gm_tpltj7umjd53udq;
extern const uint32_t gm_tpltj7umjd53udq_i[];
extern const gm_tmpl_piece gm_tpltj7umjd53udq_p[];
extern const gm_spec *const gm_tpltj7umjd53udq_s[];
extern const gm_spec *const gm_tpltl0rfkesf8ms_s[];
extern const gm_spec *const gm_tplto3kksb9sot8_s[];
extern const gm_spec *const gm_tpltvrl7dp7h9m1_s[];
extern const gm_tmpl gm_tplu0ijdfgp8vs3;
extern const uint32_t gm_tplu0ijdfgp8vs3_i[];
extern const gm_tmpl_piece gm_tplu0ijdfgp8vs3_p[];
extern const gm_spec *const gm_tplu0ijdfgp8vs3_s[];
extern const gm_tmpl_piece gm_tplu0n2ra1s30o8_p[];
extern const gm_spec *const gm_tplu0rdj3ds7u0l_s[];
extern const gm_tmpl_piece gm_tplu1iq79c95f9r_p[];
extern const uint32_t gm_tplu2kaori4llai_i[];
extern const gm_tmpl_piece gm_tplu2kaori4llai_p[];
extern const gm_tmpl_piece gm_tplu2tisf3oaee8_p[];
extern const gm_tmpl gm_tplu445e39mmi7b;
extern const uint32_t gm_tplu445e39mmi7b_i[];
extern const gm_tmpl_piece gm_tplu445e39mmi7b_p[];
extern const gm_spec *const gm_tplu445e39mmi7b_s[];
extern const uint32_t gm_tplu4465vjgoqre_i[];
extern const uint32_t gm_tplu58b6rd4mq28_i[];
extern const gm_tmpl_piece gm_tplu67atara5p0u_p[];
extern const gm_tmpl_piece gm_tplu7k4jvnnpqko_p[];
extern const gm_tmpl gm_tplu9uohqqitldd;
extern const uint32_t gm_tplu9uohqqitldd_i[];
extern const gm_tmpl_piece gm_tplu9uohqqitldd_p[];
extern const gm_spec *const gm_tplu9uohqqitldd_s[];
extern const gm_tmpl gm_tplujvihvrjm2o2;
extern const uint32_t gm_tplujvihvrjm2o2_i[];
extern const gm_tmpl_piece gm_tplujvihvrjm2o2_p[];
extern const gm_spec *const gm_tplujvihvrjm2o2_s[];
extern const gm_tmpl_piece gm_tplum1i7fq87rvg_p[];
extern const gm_tmpl_piece gm_tplumuahjb5m8m8_p[];
extern const gm_tmpl_piece gm_tplupuvr4efpn1v_p[];
extern const gm_tmpl gm_tplurleasos6378;
extern const uint32_t gm_tplurleasos6378_i[];
extern const gm_tmpl_piece gm_tplurleasos6378_p[];
extern const gm_spec *const gm_tplurleasos6378_s[];
extern const gm_tmpl gm_tplutkid6t0497p;
extern const uint32_t gm_tplutkid6t0497p_i[];
extern const gm_tmpl_piece gm_tplutkid6t0497p_p[];
extern const gm_spec *const gm_tplutkid6t0497p_s[];
extern const gm_tmpl_piece gm_tpluue9jh13g9df_p[];
extern const gm_tmpl_piece gm_tplv3tv8ufguj7s_p[];
extern const gm_tmpl_piece gm_tplv516qd7l6o3q_p[];
extern const uint32_t gm_tplv8ckuk7p1s8m_i[];
extern const gm_tmpl gm_tplv8tsq846c0lj;
extern const uint32_t gm_tplv8tsq846c0lj_i[];
extern const gm_tmpl_piece gm_tplv8tsq846c0lj_p[];
extern const gm_spec *const gm_tplv8tsq846c0lj_s[];
extern const gm_tmpl_piece gm_tplvbotf15ps5s5_p[];
extern const gm_spec *const gm_tplvc9hnrt45n6d_s[];
extern const gm_spec *const gm_tplvkvnlb2orh55_s[];
extern const uint32_t gm_tplvonunpuh0kn8_i[];
extern const gm_tmpl gm_tplvps26ts7s25j;
extern const uint32_t gm_tplvps26ts7s25j_i[];
extern const gm_tmpl_piece gm_tplvps26ts7s25j_p[];
extern const gm_spec *const gm_tplvps26ts7s25j_s[];
extern const uint32_t gm_tplvqfop4uu1u5q_i[];
extern const uint32_t gm_tplvqtc1muq8317_i[];
extern const gm_tmpl gm_tplvsi2nj3fl777;
extern const uint32_t gm_tplvsi2nj3fl777_i[];
extern const gm_tmpl_piece gm_tplvsi2nj3fl777_p[];
extern const gm_spec *const gm_tplvsi2nj3fl777_s[];
extern const gm_spec *const gm_tplvvic2bq8a97l_s[];
extern const gm_type gm_tytje7cegoml;
extern const gm_variant gm_tytje7cegoml_v[];
inline __attribute__((aligned(4))) gm_b16_8 gm_f_args_6h3q549(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_args_6h3q549 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    size_t argn2; const void *argp2 = gm_args(&argn2);
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(argp2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(argn2));
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_oq9aajs(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_oq9aajs F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exit_3f2ui1h(void *env, gm_node *cx, gm_node *inst, uint8_t a0) {
    struct gm_fr_exit_3f2ui1h F;
    uint8_t gm_l0; /* code */
    GM_STACK_CHECK_SHALLOW(&F, 4u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = gm_l0;
    gm_tqs5p4n2tq19v t3;
    GM_ST(uint8_t, ((uint8_t *)&t3), t2);
    ((uint8_t *)&t3)[1] = 1;
    GM_ST(gm_tqs5p4n2tq19v, inst->result, t3);
    gm_unw.kind = GM_BREAK; gm_unw.frame = inst->with_frame; gm_unw.label = inst->with_label; gm_unw.is_err = 0;
    goto gm_lad;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_pu4l0vm(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_for_body_pu4l0vm F;
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        {
            {
                memmove(((uint8_t *)&F.l1), ((uint8_t *)&F.l0), 56);
            }
            {
                void * t4 = (void *)((uint8_t *)&((struct gm_fr_overlays_6rdbiin *)((&F.h)->up))->l1);
                gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                gm_b16_8 t6 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l1) + 16) + 24));
                gm_t6j6smj7qoctu t7;
                GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t5);
                GM_ST(gm_b16_8, ((uint8_t *)&t7 + 16), t6);
                gm_b0_1 t8 = gm_f_push_302k12h((void *)NULL, cx, NULL, t4, &t7);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfpg6jsb3cfp6, 395, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_u826c5m(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_u826c5m F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* w */
    GM_STACK_CHECK(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t6 = (t5 > ((uint64_t)0ULL));
            if (t6) {
                void * t7 = (void *)((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l1);
                gm_b16_8 t8 = gm_l1;
                gm_b16_8 t9 = gm_f_lowered_hjd29r4((void *)NULL, cx, NULL, t8);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t10 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t7, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 80, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_u826c5m_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_u826c5m F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* w */
    GM_STACK_CHECK(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t6 = (t5 > ((uint64_t)0ULL));
            if (t6) {
                void * t7 = (void *)((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l1);
                gm_b16_8 t8 = gm_l1;
                gm_b16_8 t9 = gm_f_lowered_hjd29r4_sso7d0d((void *)NULL, cx, NULL, t8);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t10 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t7, t9);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 80, 5);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_302k12h(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_302k12h F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_oq9aajs();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5c6uc3s((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5c6uc3s(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5c6uc3s F;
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
inline __attribute__((aligned(4))) void gm_f_var_vamklqg(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_var_vamklqg F;
    gm_b16_8 gm_l0; /* name */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    const uint8_t *ev3; size_t evn3;
    bool evok3 = gm_env_var((const uint8_t *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), &ev3, &evn3);
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(ev3));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(evn3));
    gm_th2lqbo77pvsc t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 20, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t5), t4);
    ((uint8_t *)&t5)[16] = 1;
    gm_th2lqbo77pvsc t6;
    memset(&t6, 0, sizeof t6);
    gm_th2lqbo77pvsc t7 = evok3 ? t5 : t6;
    memmove(gm_out, ((uint8_t *)&t7), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
const char gm_src2lvi3hi0vkjl[] = "compiler/check/dead_domain.gm";
const char gm_src3m73omiakl12[] = "compiler/cgen/outline.gm";
const char gm_src3nt8pf0qk5gn[] = "compiler/load/toml.gm";
const char gm_src5bc4unh0r6k6[] = "compiler/doc/doc.gm";
const char gm_src6c128h826nsg[] = "compiler/interp/calls.gm";
const char gm_src6lm8esmv16p1[] = "compiler/sema/names.gm";
const char gm_srcb2hdor4f6g0q[] = "compiler/ide/walk.gm";
const char gm_srcb7e7uf3pvdko[] = "compiler/lsp/workspace.gm";
const char gm_srcbu4asq8trfta[] = "compiler/interp/vm_lir.gm";
const char gm_srcckqm4prfktot[] = "compiler/ide/facts.gm";
const char gm_srcddjnq2mhhonr[] = "compiler/cgen/wasi.gm";
const char gm_srcfu9jja65n43a[] = "compiler/native/lower_inst.gm";
const char gm_srcg5tbkoobn22q[] = "lib/std/toml/literals.gm";
const char gm_srcgn3g63pqsdup[] = "compiler/driver/link.gm";
const char gm_srch2l5nl06vsci[] = "compiler/check/expr.gm";
const char gm_srchntnl6m6g3am[] = "compiler/interp/threads.gm";
const char gm_srcmj20te78r22f[] = "compiler/pkg/cache.gm";
const char gm_srcortc7ha7mjs2[] = "compiler/interp/vm_call.gm";
const char gm_srcpasdlhudqeq3[] = "compiler/native/lower_with.gm";
const char gm_srcpgdn9lqvbb1r[] = "compiler/cgen/safe_views.gm";
const char gm_srcpmlh93537vbl[] = "compiler/parse/pattern.gm";
const char gm_srcr4rtaks1p4d4[] = "compiler/cgen/safe_scopes.gm";
const char gm_srcrcnt1ckksp3u[] = "compiler/check/field.gm";
const char gm_srculpag43u4cfa[] = "<core>/system_io.gm";
const char gm_srcv3b9otfi5rpg[] = "compiler/native/emit.gm";
const gm_c695aum3fk1_t gm_c695aum3fk1[1] __attribute__((aligned(8))) = {{(const void *)(gm_c6j8kar54p4), {2,0,0,0,0,0,0,0}}};
const gm_c6mgd0fj5ak_t gm_c6mgd0fj5ak[1] __attribute__((aligned(8))) = {{(const void *)(gm_ce15qpuur9d), {36,0,0,0,0,0,0,0}}};
const gm_cbhscreer1c_t gm_cbhscreer1c[1] __attribute__((aligned(8))) = {{(const void *)(gm_c4f7v5er3vm), {16,0,0,0,0,0,0,0}, (const void *)(gm_cd4f93fbuq6), {2,0,0,0,0,0,0,0}, (const void *)(gm_c0emjeitj17), {3,0,0,0,0,0,0,0}, (const void *)(gm_c2hj25jp1q8), {5,0,0,0,0,0,0,0}, (const void *)(gm_cqfoban7l5a), {4,0,0,0,0,0,0,0}, (const void *)(gm_c6ej0m90bf0), {5,0,0,0,0,0,0,0}, (const void *)(gm_c98lb46hl68), {14,0,0,0,0,0,0,0}, (const void *)(gm_cpfds3vl5qm), {11,0,0,0,0,0,0,0}, (const void *)(gm_cqm2a6i3c0a), {12,0,0,0,0,0,0,0}, (const void *)(gm_c59g5te78bs), {8,0,0,0,0,0,0,0}, (const void *)(gm_c0o0tugka60), {7,0,0,0,0,0,0,0}, (const void *)(gm_ccceq61ke3a), {3,0,0,0,0,0,0,0}, (const void *)(gm_ceclao5kgu9), {14,0,0,0,0,0,0,0}, (const void *)(gm_cg10piafls0), {6,0,0,0,0,0,0,0}, (const void *)(gm_cf029ssb0mp), {14,0,0,0,0,0,0,0}, (const void *)(gm_c10ffsrgt1k), {5,0,0,0,0,0,0,0}, (const void *)(gm_civ2ud9c5po), {10,0,0,0,0,0,0,0}, (const void *)(gm_cfvcca8ruj1), {6,0,0,0,0,0,0,0}, (const void *)(gm_co7ujjngko6), {16,0,0,0,0,0,0,0}, (const void *)(gm_ci4pkcd01ki), {3,0,0,0,0,0,0,0}, (const void *)(gm_cqm5n0ldo0h), {13,0,0,0,0,0,0,0}, (const void *)(gm_c7vjsvuchav), {4,0,0,0,0,0,0,0}, (const void *)(gm_ce2b5on0vjg), {15,0,0,0,0,0,0,0}, (const void *)(gm_chc3giaorfv), {2,0,0,0,0,0,0,0}, (const void *)(gm_csg6s4f266b), {12,0,0,0,0,0,0,0}, (const void *)(gm_c81vs5k18h7), {10,0,0,0,0,0,0,0}, (const void *)(gm_c86g9nqugnt), {13,0,0,0,0,0,0,0}, (const void *)(gm_cs7mo4s633e), {4,0,0,0,0,0,0,0}, (const void *)(gm_cfrpq8kj96t), {17,0,0,0,0,0,0,0}, (const void *)(gm_ctql784ua4d), {3,0,0,0,0,0,0,0}, (const void *)(gm_c9cch2tm6i7), {13,0,0,0,0,0,0,0}, (const void *)(gm_cgm1ahhcek9), {4,0,0,0,0,0,0,0}, (const void *)(gm_ct1odh8b6pq), {12,0,0,0,0,0,0,0}, (const void *)(gm_csggqjbh6aa), {7,0,0,0,0,0,0,0}, (const void *)(gm_cjl4601995t), {13,0,0,0,0,0,0,0}, (const void *)(gm_crd2ge22119), {6,0,0,0,0,0,0,0}, (const void *)(gm_cvvj36v1lno), {12,0,0,0,0,0,0,0}, (const void *)(gm_ccju38ilqnu), {6,0,0,0,0,0,0,0}, (const void *)(gm_cve7t1vcj4u), {10,0,0,0,0,0,0,0}, (const void *)(gm_cnk4ekqee10), {7,0,0,0,0,0,0,0}, (const void *)(gm_cbd29a4ru9k), {11,0,0,0,0,0,0,0}, (const void *)(gm_cohs4vmih44), {3,0,0,0,0,0,0,0}, (const void *)(gm_c8hkb2fvbs3), {12,0,0,0,0,0,0,0}, (const void *)(gm_cjhlsbpuja0), {6,0,0,0,0,0,0,0}, (const void *)(gm_cqob62t69si), {12,0,0,0,0,0,0,0}, (const void *)(gm_c2n30o6p5rm), {4,0,0,0,0,0,0,0}, (const void *)(gm_cg8kccif0rg), {13,0,0,0,0,0,0,0}, (const void *)(gm_csldcr3pgm3), {3,0,0,0,0,0,0,0}, (const void *)(gm_cv71b3tqo13), {13,0,0,0,0,0,0,0}, (const void *)(gm_cg8fuu8b6b5), {3,0,0,0,0,0,0,0}, (const void *)(gm_c6k5gehn8jo), {13,0,0,0,0,0,0,0}, (const void *)(gm_cim1lkek593), {7,0,0,0,0,0,0,0}, (const void *)(gm_cbhpedmuvm2), {12,0,0,0,0,0,0,0}, (const void *)(gm_car61cv9dbf), {4,0,0,0,0,0,0,0}, (const void *)(gm_cc2ev8qmage), {10,0,0,0,0,0,0,0}, (const void *)(gm_cc3u1rvem4m), {4,0,0,0,0,0,0,0}, (const void *)(gm_cmvsf9hingh), {10,0,0,0,0,0,0,0}, (const void *)(gm_c583a6noc86), {4,0,0,0,0,0,0,0}, (const void *)(gm_cokaqjqq180), {13,0,0,0,0,0,0,0}, (const void *)(gm_cppl2vlging), {5,0,0,0,0,0,0,0}, (const void *)(gm_cvutccafhbd), {13,0,0,0,0,0,0,0}, (const void *)(gm_c6glt8b6rqa), {5,0,0,0,0,0,0,0}, (const void *)(gm_crhm0vcq8u6), {10,0,0,0,0,0,0,0}, (const void *)(gm_c8l59o1q5i1), {5,0,0,0,0,0,0,0}, (const void *)(gm_c33qal441g5), {15,0,0,0,0,0,0,0}, (const void *)(gm_cvtu5mte568), {5,0,0,0,0,0,0,0}, (const void *)(gm_cl0m1pk2mpb), {12,0,0,0,0,0,0,0}, (const void *)(gm_cnn8fqhpqqe), {6,0,0,0,0,0,0,0}, (const void *)(gm_cltj8bcgpf5), {13,0,0,0,0,0,0,0}, (const void *)(gm_cfplnhppn86), {4,0,0,0,0,0,0,0}, (const void *)(gm_cidin35pum3), {13,0,0,0,0,0,0,0}, (const void *)(gm_cpbj0me6jah), {4,0,0,0,0,0,0,0}, (const void *)(gm_co5512dcj7i), {9,0,0,0,0,0,0,0}, (const void *)(gm_co01orc0te1), {8,0,0,0,0,0,0,0}, (const void *)(gm_ci2402d2hhc), {11,0,0,0,0,0,0,0}, (const void *)(gm_cm8kbsuigmj), {7,0,0,0,0,0,0,0}, (const void *)(gm_crdvtrvtbi3), {14,0,0,0,0,0,0,0}, (const void *)(gm_c7jikq4ggbu), {8,0,0,0,0,0,0,0}, (const void *)(gm_cllju3hn0st), {10,0,0,0,0,0,0,0}, (const void *)(gm_c7dp33o2jfc), {6,0,0,0,0,0,0,0}, (const void *)(gm_cnf15t9ql2r), {13,0,0,0,0,0,0,0}, (const void *)(gm_c0nv99qabho), {7,0,0,0,0,0,0,0}, (const void *)(gm_crgf9erj2li), {11,0,0,0,0,0,0,0}, (const void *)(gm_cgq5acta3cn), {7,0,0,0,0,0,0,0}, (const void *)(gm_csehpqiri33), {14,0,0,0,0,0,0,0}, (const void *)(gm_c9rethb3j04), {8,0,0,0,0,0,0,0}, (const void *)(gm_c816s01fg7o), {9,0,0,0,0,0,0,0}, (const void *)(gm_c2jik3onaam), {7,0,0,0,0,0,0,0}, (const void *)(gm_c3t9j4os74u), {13,0,0,0,0,0,0,0}, (const void *)(gm_c8oatsru1jm), {2,0,0,0,0,0,0,0}, (const void *)(gm_cmoa94k7or4), {20,0,0,0,0,0,0,0}, (const void *)(gm_cbu17hrrfed), {2,0,0,0,0,0,0,0}, (const void *)(gm_c264f0qs8io), {11,0,0,0,0,0,0,0}, (const void *)(gm_c418sdr24t7), {4,0,0,0,0,0,0,0}, (const void *)(gm_c8bsr7cgh3j), {18,0,0,0,0,0,0,0}, (const void *)(gm_c8mpht5ip9j), {4,0,0,0,0,0,0,0}, (const void *)(gm_cnqset61sji), {17,0,0,0,0,0,0,0}, (const void *)(gm_ctecheielfa), {1,0,0,0,0,0,0,0}, (const void *)(gm_cosm4fn6eve), {12,0,0,0,0,0,0,0}, (const void *)(gm_cslsq4l73kp), {3,0,0,0,0,0,0,0}, (const void *)(gm_cdvttr1pvnr), {15,0,0,0,0,0,0,0}, (const void *)(gm_ci23an19u07), {5,0,0,0,0,0,0,0}, (const void *)(gm_c4tvf8kfd7m), {16,0,0,0,0,0,0,0}, (const void *)(gm_cjkj2k9ufbk), {6,0,0,0,0,0,0,0}, (const void *)(gm_cto2efpgimf), {7,0,0,0,0,0,0,0}, (const void *)(gm_c1agavde478), {5,0,0,0,0,0,0,0}, (const void *)(gm_cql4mjtqcjn), {13,0,0,0,0,0,0,0}, (const void *)(gm_c4nirk94p0t), {6,0,0,0,0,0,0,0}, (const void *)(gm_cjvnhn00u4t), {13,0,0,0,0,0,0,0}, (const void *)(gm_cbshkufuroq), {6,0,0,0,0,0,0,0}, (const void *)(gm_cjt3l7htolp), {13,0,0,0,0,0,0,0}, (const void *)(gm_c1rlmsn234s), {7,0,0,0,0,0,0,0}, (const void *)(gm_c30vu5r76dh), {18,0,0,0,0,0,0,0}, (const void *)(gm_clkgmp93f31), {6,0,0,0,0,0,0,0}, (const void *)(gm_cttkical913), {11,0,0,0,0,0,0,0}, (const void *)(gm_ch9dlar6a9n), {8,0,0,0,0,0,0,0}, (const void *)(gm_cdos8jtiikf), {13,0,0,0,0,0,0,0}, (const void *)(gm_c9jc18grrgf), {6,0,0,0,0,0,0,0}, (const void *)(gm_c78abmca03o), {13,0,0,0,0,0,0,0}, (const void *)(gm_cjf1ntkldrr), {7,0,0,0,0,0,0,0}, (const void *)(gm_ccq1ic72nb2), {14,0,0,0,0,0,0,0}, (const void *)(gm_c0cvg403c0s), {6,0,0,0,0,0,0,0}, (const void *)(gm_c88ce8ib2d1), {14,0,0,0,0,0,0,0}, (const void *)(gm_c5v8no5fc62), {2,0,0,0,0,0,0,0}, (const void *)(gm_cedq6b4ttpp), {11,0,0,0,0,0,0,0}, (const void *)(gm_c6s0f6lbp98), {6,0,0,0,0,0,0,0}, (const void *)(gm_cr19i88nd9q), {10,0,0,0,0,0,0,0}, (const void *)(gm_clu4fv0pm5k), {3,0,0,0,0,0,0,0}, (const void *)(gm_cpaqp63radj), {12,0,0,0,0,0,0,0}, (const void *)(gm_ccv8r51in2p), {3,0,0,0,0,0,0,0}, (const void *)(gm_c64lma3f0q6), {12,0,0,0,0,0,0,0}, (const void *)(gm_cubo88ud89t), {3,0,0,0,0,0,0,0}, (const void *)(gm_c0fmsmsmlcj), {6,0,0,0,0,0,0,0}, (const void *)(gm_cjgs9qd5v6k), {5,0,0,0,0,0,0,0}, (const void *)(gm_ciupo3j0aia), {6,0,0,0,0,0,0,0}, (const void *)(gm_ceo50ect6mt), {5,0,0,0,0,0,0,0}, (const void *)(gm_cmbr0qp5t5i), {7,0,0,0,0,0,0,0}, (const void *)(gm_cq1tjr228o4), {5,0,0,0,0,0,0,0}, (const void *)(gm_c78e6kk236b), {6,0,0,0,0,0,0,0}, (const void *)(gm_c8ga70gtg9s), {5,0,0,0,0,0,0,0}, (const void *)(gm_cgk2iceckd6), {6,0,0,0,0,0,0,0}, (const void *)(gm_ch2k5atbqe3), {3,0,0,0,0,0,0,0}}};
const gm_cftc9ncjfm7_t gm_cftc9ncjfm7[1] __attribute__((aligned(8))) = {{(const void *)(gm_c1i8nujdgu3), {48,0,0,0,0,0,0,0}}};
const gm_ciauh9u3dso_t gm_ciauh9u3dso[1] __attribute__((aligned(8))) = {{(const void *)(gm_c0nmflsjn73), {33,0,0,0,0,0,0,0}, (const void *)(gm_c0a12hgb92j), {36,0,0,0,0,0,0,0}, (const void *)(gm_ch2achv2lgd), {11,0,0,0,0,0,0,0}, (const void *)(gm_cddo5hhe5nr), {18,0,0,0,0,0,0,0}, (const void *)(gm_cq5tmp9hkoj), {26,0,0,0,0,0,0,0}, (const void *)(gm_credf759dhv), {29,0,0,0,0,0,0,0}, (const void *)(gm_c1gs1htr6f5), {30,0,0,0,0,0,0,0}, (const void *)(gm_c6q5kcgglgv), {31,0,0,0,0,0,0,0}, (const void *)(gm_clcdiaiqroa), {36,0,0,0,0,0,0,0}, (const void *)(gm_c6fvrdk2b0n), {22,0,0,0,0,0,0,0}, (const void *)(gm_c8anr3qu9ks), {42,0,0,0,0,0,0,0}, (const void *)(gm_cpd1659g7v0), {25,0,0,0,0,0,0,0}, (const void *)(gm_c5kurbprf62), {22,0,0,0,0,0,0,0}, (const void *)(gm_ckq6e7hrc93), {13,0,0,0,0,0,0,0}, (const void *)(gm_com4t85th4l), {21,0,0,0,0,0,0,0}, (const void *)(gm_cdh5qiilgrn), {13,0,0,0,0,0,0,0}, (const void *)(gm_cfegv7iipka), {14,0,0,0,0,0,0,0}, (const void *)(gm_cd7v519ep5g), {29,0,0,0,0,0,0,0}, (const void *)(gm_c9dl546kbus), {29,0,0,0,0,0,0,0}, (const void *)(gm_c52vg2uusgn), {14,0,0,0,0,0,0,0}, (const void *)(gm_cpdomj1c29b), {13,0,0,0,0,0,0,0}, (const void *)(gm_cpaem8dtcoi), {10,0,0,0,0,0,0,0}, (const void *)(gm_csrkakoja9p), {11,0,0,0,0,0,0,0}, (const void *)(gm_ch4t1ng8gsj), {10,0,0,0,0,0,0,0}, (const void *)(gm_cb2j9mv5q4d), {19,0,0,0,0,0,0,0}, (const void *)(gm_ctn7jon5qtm), {26,0,0,0,0,0,0,0}}};
const gm_cirof5sg15a_t gm_cirof5sg15a[1] __attribute__((aligned(8))) = {{(const void *)(gm_csv90mq299g), {231,0,0,0,0,0,0,0}}};
const gm_cjr3tjj87ef_t gm_cjr3tjj87ef[1] __attribute__((aligned(8))) = {{(const void *)(gm_clcchfce70r), {32,0,0,0,0,0,0,0}}};
const gm_cl074tnvacc_t gm_cl074tnvacc[1] __attribute__((aligned(8))) = {{(const void *)(gm_cqn2mciirkb), {9,0,0,0,0,0,0,0}}};
const gm_copjro032f6_t gm_copjro032f6[1] __attribute__((aligned(8))) = {{{0,0,0,0,0,0,0,0}, (const void *)(gm_c31001stuup), {13,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_cfttcejpcms), {16,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cvstm8ou34t), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c86qumbhp05), {41,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_c8m179fh023), {7,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c64s6sb4sn9), {4,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_cujjhoktdvt), {41,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0}, (const void *)(gm_cfuj2llrtlq), {9,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ca1i0k08hoj), {9,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccab6khnhmn), {51,0,0,0,0,0,0,0,3,0,0,0,0,0,0,0}, (const void *)(gm_cfrlu86gp47), {6,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c3m502r9e16), {5,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ctra10i5avi), {21,0,0,0,0,0,0,0,4,0,0,0,0,0,0,0}, (const void *)(gm_cj2569turei), {6,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c30av4qfbt9), {23,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ckn1choh3ui), {25,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c6u4h3srhov), {31,0,0,0,0,0,0,0,5,0,0,0,0,0,0,0}, (const void *)(gm_ctl5roav6p4), {8,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_cb3qhlsrklq), {6,0,0,0,0,0,0,0}, (const void *)(gm_ceu6v9om2dk), {15,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_crvhai9iag7), {35,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cgsb4vdp8u1), {38,0,0,0,0,0,0,0,6,0,0,0,0,0,0,0}, (const void *)(gm_c61qv5675vc), {2,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_crttk8o9485), {9,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c3b66huh167), {150,0,0,0,0,0,0,0,7,0,0,0,0,0,0,0}, (const void *)(gm_c570bgj31s2), {2,0,0,0,0,0,0,0,2,0,0,0,0,0,0,0}, (const void *)(gm_ciqrn504k8k), {4,0,0,0,0,0,0,0}, (const void *)(gm_cckkk9i604p), {11,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cbsebiq1p67), {5,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c310m7rgmqq), {51,0,0,0,0,0,0,0,8,0,0,0,0,0,0,0}, (const void *)(gm_crddmct55sq), {8,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_csrii286t1u), {5,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ca00lbkq8a6), {39,0,0,0,0,0,0,0,9,0,0,0,0,0,0,0}, (const void *)(gm_c88tia8v7a9), {8,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_ckecold1giu), {4,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cap2pevs5d7), {10,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ctd8je0lupn), {60,0,0,0,0,0,0,0,10,0,0,0,0,0,0,0}, (const void *)(gm_cgmp0va57g3), {5,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cjrit27tvl5), {10,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ca8mmmmm2cq), {98,0,0,0,0,0,0,0,11,0,0,0,0,0,0,0}, (const void *)(gm_c4eiqep2n0u), {9,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_cnq0djcpaes), {4,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c4sc0lubfqj), {10,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cps1bptmplv), {146,0,0,0,0,0,0,0,12,0,0,0,0,0,0,0}, (const void *)(gm_clchl8utkfc), {13,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cctsm2s87el), {10,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c70jcg669ii), {44,0,0,0,0,0,0,0,13,0,0,0,0,0,0,0}, (const void *)(gm_chrou4n2h7e), {9,0,0,0,0,0,0,0,3,0,0,0,0,0,0,0}, (const void *)(gm_cbdr4br0jt6), {1,0,0,0,0,0,0,0}, (const void *)(gm_cno26of5a7u), {8,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c4kkib26ggi), {4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ck4tba8fb12), {87,0,0,0,0,0,0,0,14,0,0,0,0,0,0,0}, (const void *)(gm_c7q4pcbii9j), {9,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_c16k3bd560r), {7,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cafpa6v60hj), {10,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ce9dcaj09r1), {65,0,0,0,0,0,0,0,15,0,0,0,0,0,0,0}, (const void *)(gm_c81sn2k9g0l), {6,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c98mgr654o2), {10,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cqghk0mki30), {43,0,0,0,0,0,0,0,16,0,0,0,0,0,0,0}, (const void *)(gm_c9cmqrb5nuj), {10,0,0,0,0,0,0,0,4,0,0,0,0,0,0,0}, (const void *)(gm_ccr8bgokjsb), {4,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c38t245tvct), {4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccs2od9vgvc), {92,0,0,0,0,0,0,0,17,0,0,0,0,0,0,0}, (const void *)(gm_c15t4vjjvd3), {9,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_cmmh9mimju5), {15,0,0,0,0,0,0,0}, (const void *)(gm_c0oqdmqdutt), {9,0,0,0,0,0,0,0}, (const void *)(gm_cnh5e2meqcl), {133,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c5c1k4hoivo), {20,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cbjh9sk1tcb), {175,0,0,0,0,0,0,0,18,0,0,0,0,0,0,0}, (const void *)(gm_cnpg2ooj43q), {10,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_cb03c1ad5oh), {1,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c4lg3tqgson), {10,0,0,0,0,0,0,0,0,1,0,0,0,0,0,0}, (const void *)(gm_cjo53irmdpb), {71,0,0,0,0,0,0,0,19,0,0,0,0,0,0,0}, (const void *)(gm_cebrh712ku4), {9,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ckvlel96bm5), {35,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c9ae5jeh9nj), {38,0,0,0,0,0,0,0,20,0,0,0,0,0,0,0}, (const void *)(gm_cqlde1925ht), {8,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cactna7apch), {35,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cusghn4ulsf), {44,0,0,0,0,0,0,0,21,0,0,0,0,0,0,0}, (const void *)(gm_ctllhfa9fbt), {9,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_cvaocofphil), {4,0,0,0,0,0,0,0}, (const void *)(gm_cgrsc4flhc5), {14,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_ce18s89m2u2), {35,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cqhm1dum488), {44,0,0,0,0,0,0,0,22,0,0,0,0,0,0,0}, (const void *)(gm_cj1bcregecg), {7,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c94f79219o3), {15,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ctqvmqummpu), {167,0,0,0,0,0,0,0,23,0,0,0,0,0,0,0}, (const void *)(gm_c2qasjcr5qo), {6,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_c5hfgidm9np), {1,0,0,0,0,0,0,0}, (const void *)(gm_cmvbnb4kg1f), {8,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_c02l533ecga), {14,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c1porvbiqi6), {195,0,0,0,0,0,0,0,24,0,0,0,0,0,0,0}, (const void *)(gm_c2lmta39ibd), {5,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cgq7ggnu657), {4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cc97bb7n3qm), {45,0,0,0,0,0,0,0,24,0,0,0,0,0,0,0}, (const void *)(gm_ccvd6nn89vj), {7,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c5j2v3315hp), {4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c82vphsr7gl), {39,0,0,0,0,0,0,0,24,0,0,0,0,0,0,0}, (const void *)(gm_cpg09psakre), {21,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_coeib7u2cpa), {5,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cct8971io60), {4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ca4b14njec4), {59,0,0,0,0,0,0,0,24,0,0,0,0,0,0,0}, (const void *)(gm_cbir49ice2h), {18,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdput8egkq), {0,0,0,0,0,0,0,0}, (const void *)(gm_c79qa1s1lpv), {0,0,0,0,0,0,0,0}, (const void *)(gm_c5vp9usq9ge), {0,0,0,0,0,0,0,0}, (const void *)(gm_c4snvpbutlj), {0,0,0,0,0,0,0,0}, (const void *)(gm_cuuf7a203o7), {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c9pbb4tt1vv), {4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cfn3nbhmpco), {45,0,0,0,0,0,0,0}}};
const gm_cp03kna2pg5_t gm_cp03kna2pg5[1] __attribute__((aligned(8))) = {{(const void *)(gm_chaen6eif0o), {15,0,0,0,0,0,0,0}, (const void *)(gm_ci5lqgheegc), {61,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cqdi2a3hgin), {16,0,0,0,0,0,0,0}, (const void *)(gm_cr3n78hm3bn), {50,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cvo7eq5o8ji), {13,0,0,0,0,0,0,0}, (const void *)(gm_cs6huovr9du), {46,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cdqdtfshgd4), {18,0,0,0,0,0,0,0}, (const void *)(gm_cqeego7bgb4), {98,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ccdrkf6s38f), {12,0,0,0,0,0,0,0}, (const void *)(gm_clui7cdnq31), {101,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cee7d410l6g), {12,0,0,0,0,0,0,0}, (const void *)(gm_ctr1s8fvopi), {58,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_car5irddvg4), {16,0,0,0,0,0,0,0}, (const void *)(gm_c3d8jcfsnkq), {70,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_c5hur80rrks), {15,0,0,0,0,0,0,0}, (const void *)(gm_cormota6icg), {40,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c6u38ef4rdp), {15,0,0,0,0,0,0,0}, (const void *)(gm_clj5j4fe48r), {28,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cualraj2v0q), {15,0,0,0,0,0,0,0}, (const void *)(gm_cl5lsi5v3da), {26,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c6vq3ug1mv3), {16,0,0,0,0,0,0,0}, (const void *)(gm_cb42o9tqcp2), {102,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_ceeb6g1h1gk), {12,0,0,0,0,0,0,0}, (const void *)(gm_ct2lqj0i8jn), {112,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_csd3ps100do), {21,0,0,0,0,0,0,0}, (const void *)(gm_c3dvm7tt4f4), {73,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_co83nucbck7), {19,0,0,0,0,0,0,0}, (const void *)(gm_cjohcd31avk), {90,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_c76orec6ach), {12,0,0,0,0,0,0,0}, (const void *)(gm_cb99br80fsc), {82,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, (const void *)(gm_cifoj5336qd), {18,0,0,0,0,0,0,0}, (const void *)(gm_cejrd7nu75t), {67,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c8pjqouuqsv), {13,0,0,0,0,0,0,0}, (const void *)(gm_c59qnp0q4ms), {63,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cajeglacjl3), {18,0,0,0,0,0,0,0}, (const void *)(gm_c17dijich2j), {83,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c58ne7ui4pa), {13,0,0,0,0,0,0,0}, (const void *)(gm_cfbqhb7pt05), {69,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c69544ter0k), {15,0,0,0,0,0,0,0}, (const void *)(gm_c099vnnrl4k), {25,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_csl3cu0mjg2), {19,0,0,0,0,0,0,0}, (const void *)(gm_c7p4meqi7ks), {41,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c0ug5g365mp), {12,0,0,0,0,0,0,0}, (const void *)(gm_crvli5t9jj7), {60,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c4d8od8j2iq), {18,0,0,0,0,0,0,0}, (const void *)(gm_c3v935br7l4), {39,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cr6pbl1t9dp), {25,0,0,0,0,0,0,0}, (const void *)(gm_cu7o6qqamdf), {77,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cvm8996eie1), {25,0,0,0,0,0,0,0}, (const void *)(gm_cae0i96m55s), {79,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c5bj8e9l5cd), {23,0,0,0,0,0,0,0}, (const void *)(gm_cao5fef24ve), {101,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_csm27dbgg59), {20,0,0,0,0,0,0,0}, (const void *)(gm_c5uhedea9io), {39,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cau2atnd303), {15,0,0,0,0,0,0,0}, (const void *)(gm_cnhi7dssba7), {67,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cmcrncrr89v), {12,0,0,0,0,0,0,0}, (const void *)(gm_cmdkb3g3vsh), {79,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_cl3ie33v28f), {13,0,0,0,0,0,0,0}, (const void *)(gm_c6j4khopbdp), {82,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c3ki7bqn6sb), {21,0,0,0,0,0,0,0}, (const void *)(gm_ca72kkkhsd1), {61,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c7fvsbve1eh), {18,0,0,0,0,0,0,0}, (const void *)(gm_cmi57r0send), {77,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, (const void *)(gm_c3kqdkhhg3s), {6,0,0,0,0,0,0,0}, (const void *)(gm_c237aavqtuh), {97,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}}};
const gm_cv98ob7u5a4_t gm_cv98ob7u5a4[1] __attribute__((aligned(8))) = {{(const void *)(gm_cqma2eq6ij1), {80,0,0,0,0,0,0,0}}};
const gm_k3o95q08cbk_t gm_k3o95q08cbk[1] __attribute__((aligned(8))) = {{(const void *)(gm_sml1jlm4abpm3), {23,0,0,0,0,0,0,0,125,0,0,0,17,0,0,0}, (const void *)(gm_sn4o5fodoh7op), {11,0,0,0,0,0,0,0}}};
const gm_k4i0jaijeuh_t gm_k4i0jaijeuh[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,218,0,0,0,13,0,0,0}, (const void *)(gm_s38tls6kgrac3), {18,0,0,0,0,0,0,0}}};
const gm_k4iff2n4q2q_t gm_k4iff2n4q2q[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,149,1,0,0,75,0,0,0}, (const void *)(gm_ssnnp97m1kei1), {7,0,0,0,0,0,0,0}}};
const gm_k78o1gv2aea_t gm_k78o1gv2aea[1] __attribute__((aligned(8))) = {{(const void *)(gm_soimgd0jo62fr), {27,0,0,0,0,0,0,0,69,1,0,0,72,0,0,0}, (const void *)(gm_srnn7fn5ngpbk), {16,0,0,0,0,0,0,0}}};
const gm_k8373ms9f8l_t gm_k8373ms9f8l[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,84,1,0,0,12,0,0,0}, (const void *)(gm_sp9jtqh284d6q), {9,0,0,0,0,0,0,0}}};
const gm_ka997j1pdm7_t gm_ka997j1pdm7[1] __attribute__((aligned(8))) = {{(const void *)(gm_sicq0s9qknrke), {24,0,0,0,0,0,0,0,217,0,0,0,47,0,0,0}, (const void *)(gm_sr249jcbafdbm), {7,0,0,0,0,0,0,0}}};
const gm_kbfa5mqttdv_t gm_kbfa5mqttdv[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbolq9au959ov), {23,0,0,0,0,0,0,0,33,0,0,0,13,0,0,0}, (const void *)(gm_ssjosr2mioid4), {11,0,0,0,0,0,0,0}}};
const gm_kboeaci7u3r_t gm_kboeaci7u3r[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb4m5qm2daehm), {21,0,0,0,0,0,0,0,149,2,0,0,39,0,0,0}, (const void *)(gm_sqvb27hiolbh8), {10,0,0,0,0,0,0,0}}};
const gm_kbsqalkcupf_t gm_kbsqalkcupf[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbolq9au959ov), {23,0,0,0,0,0,0,0,195,1,0,0,13,0,0,0}, (const void *)(gm_sflhdmiiuubcb), {8,0,0,0,0,0,0,0}}};
const gm_kceetpd3g85_t gm_kceetpd3g85[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4bf0k692g3lg), {28,0,0,0,0,0,0,0,140,0,0,0,22,0,0,0}, (const void *)(gm_s170memutnvs0), {18,0,0,0,0,0,0,0}}};
const gm_kdvrlsu40v3_t gm_kdvrlsu40v3[1] __attribute__((aligned(8))) = {{(const void *)(gm_ssjpne8pvea7e), {22,0,0,0,0,0,0,0,91,1,0,0,12,0,0,0}, (const void *)(gm_sggu41bl4dhcs), {4,0,0,0,0,0,0,0}}};
const gm_ke1o9nchpfo_t gm_ke1o9nchpfo[1] __attribute__((aligned(8))) = {{(const void *)(gm_sljn8aau5qd4v), {22,0,0,0,0,0,0,0,24,0,0,0,5,0,0,0}, (const void *)(gm_s1k6vrpuaktdj), {12,0,0,0,0,0,0,0}}};
const gm_kibr35ilp54_t gm_kibr35ilp54[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp0l171g2m7ho), {24,0,0,0,0,0,0,0,119,1,0,0,12,0,0,0}, (const void *)(gm_sk024chguo1g1), {8,0,0,0,0,0,0,0}}};
const gm_kjfj7vb8sn3_t gm_kjfj7vb8sn3[1] __attribute__((aligned(8))) = {{(const void *)(gm_s2lvi3hi0vkjl), {29,0,0,0,0,0,0,0,90,1,0,0,28,0,0,0}, (const void *)(gm_sn1r957vteiku), {7,0,0,0,0,0,0,0}}};
const gm_kksbkr085jq_t gm_kksbkr085jq[1] __attribute__((aligned(8))) = {{(const void *)(gm_sgnue6os4vmvd), {28,0,0,0,0,0,0,0,253,1,0,0,16,0,0,0}, (const void *)(gm_sr5dv5eplgm5r), {12,0,0,0,0,0,0,0}}};
const gm_kl1t9usf1va_t gm_kl1t9usf1va[1] __attribute__((aligned(8))) = {{(const void *)(gm_spit8mdn0781q), {25,0,0,0,0,0,0,0,102,1,0,0,27,0,0,0}, (const void *)(gm_sqofj6305nq58), {7,0,0,0,0,0,0,0}}};
const gm_kmnalubd2lf_t gm_kmnalubd2lf[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb9ccvcdlp6nm), {24,0,0,0,0,0,0,0,224,0,0,0,44,0,0,0}, (const void *)(gm_sqmomruhb75c5), {7,0,0,0,0,0,0,0}}};
const gm_knjegli7s8j_t gm_knjegli7s8j[1] __attribute__((aligned(8))) = {{(const void *)(gm_skqas99ada0fa), {25,0,0,0,0,0,0,0,107,0,0,0,29,0,0,0}, (const void *)(gm_sqbeg0292ok95), {6,0,0,0,0,0,0,0}}};
const gm_kojtndgobcj_t gm_kojtndgobcj[1] __attribute__((aligned(8))) = {{(const void *)(gm_s6unagr666v56), {21,0,0,0,0,0,0,0,71,2,0,0,9,0,0,0}, (const void *)(gm_s4jglh3q4fib8), {11,0,0,0,0,0,0,0}}};
const gm_kolj4fg0u25_t gm_kolj4fg0u25[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7cks7bv4b1j4), {27,0,0,0,0,0,0,0,219,0,0,0,14,0,0,0}, (const void *)(gm_s38tls6kgrac3), {18,0,0,0,0,0,0,0}}};
const gm_kppf7rmfvgk_t gm_kppf7rmfvgk[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb7e7uf3pvdko), {25,0,0,0,0,0,0,0,81,0,0,0,50,0,0,0}, (const void *)(gm_stucn95m8hs6h), {8,0,0,0,0,0,0,0}}};
const gm_kqc13m8a50q_t gm_kqc13m8a50q[1] __attribute__((aligned(8))) = {{(const void *)(gm_shntnl6m6g3am), {26,0,0,0,0,0,0,0,65,1,0,0,9,0,0,0}, (const void *)(gm_sic6qqim15h1p), {14,0,0,0,0,0,0,0}}};
const gm_kvi5lob0ltm_t gm_kvi5lob0ltm[1] __attribute__((aligned(8))) = {{(const void *)(gm_sue4ionbe9lgh), {20,0,0,0,0,0,0,0,113,0,0,0,21,0,0,0}, (const void *)(gm_s8e72gdumihb1), {6,0,0,0,0,0,0,0}}};
const gm_kvp9m9fg1c2_t gm_kvp9m9fg1c2[1] __attribute__((aligned(8))) = {{(const void *)(gm_soa5tg48qb85s), {21,0,0,0,0,0,0,0,97,0,0,0,13,0,0,0}, (const void *)(gm_sovlckpk2gctr), {15,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl00nmcu166crh_s[] = {NULL};
const gm_spec *const gm_tpl00rv7vuig9ur_s[] = {NULL};
const gm_spec *const gm_tpl0e4rd6ag9tqa_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl0e782j7cr191_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl0oli8trq10sp_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl0rcpsn4p91ap_s[] = {NULL};
const gm_spec *const gm_tpl0s5pedus6lo1_s[] = {NULL, NULL};
const gm_spec *const gm_tpl13c887f2o944_s[] = {NULL};
const gm_spec *const gm_tpl15v8rvh46nek_s[] = {NULL};
const gm_spec *const gm_tpl1a3usdkusvtq_s[] = {NULL, NULL};
const gm_spec *const gm_tpl1gtefnja08ps_s[] = {&(gm_spec){32, 0, 0, 0, 1, 1, 2u, -1}};
const gm_spec *const gm_tpl1ige45obm306_s[] = {NULL, NULL};
const gm_spec *const gm_tpl1jdo63itgjkn_s[] = {NULL};
const gm_spec *const gm_tpl1kmako3cfauf_s[] = {NULL};
const gm_spec *const gm_tpl1nu6rmh8q2pa_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl1sdu3l536hkg_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl1u24a06iag0n_s[] = {NULL};
const gm_spec *const gm_tpl21i1s6vvb3m4_s[] = {NULL};
const gm_spec *const gm_tpl2cu8a737thpj_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl2u97uspakqd9_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl31lgghh3mal3_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl32a3esdpchum_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl3ttr7njhqa54_s[] = {NULL};
const gm_spec *const gm_tpl3vfd4n54b4lf_s[] = {NULL};
const gm_spec *const gm_tpl4aenjc55fjmk_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl4js09etrrdbl_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl51u3ki3ilqou_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl59r7h6035548_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5cgoa6ddohcv_s[] = {NULL};
const gm_spec *const gm_tpl5i3t8j31ai9t_s[] = {NULL};
const gm_spec *const gm_tpl5opkscth21e3_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl5pcqlvivvo1s_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl5q4rr3nd9637_s[] = {NULL};
const gm_spec *const gm_tpl5qkek6smv4rg_s[] = {NULL};
const gm_spec *const gm_tpl5svfna5ij5ui_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl60na9lt7qpkj_s[] = {NULL, NULL};
const gm_spec *const gm_tpl61n2hscg0et2_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl679meuua0qeo_s[] = {NULL};
const gm_spec *const gm_tpl6bjoajp2fh2n_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl6jo4mmkdq2l1_s[] = {NULL};
const gm_spec *const gm_tpl6ptbf3l6su1b_s[] = {NULL};
const gm_spec *const gm_tpl6rsespo9a6nq_s[] = {NULL};
const gm_spec *const gm_tpl6s7ufou2uts6_s[] = {NULL};
const gm_spec *const gm_tpl737bm31hf71o_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl75bcbum1ntsg_s[] = {&(gm_spec){32, 0, 0, 0, 0, 0, 0u, 3}};
const gm_spec *const gm_tpl7da8g7lhjmr1_s[] = {NULL};
const gm_spec *const gm_tpl7eehu7c1eqka_s[] = {NULL};
const gm_spec *const gm_tpl7fidi6dd68n3_s[] = {NULL};
const gm_spec *const gm_tpl7sqjangpsngf_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl8d08a3q8htau_s[] = {NULL, NULL};
const gm_spec *const gm_tpl8gtkip9ins8o_s[] = {NULL};
const gm_spec *const gm_tpl8v9uhia7uc1b_s[] = {NULL};
const gm_spec *const gm_tpl9225uv77leci_s[] = {NULL};
const gm_spec *const gm_tpl9ibjmfjq0iar_s[] = {NULL};
const gm_spec *const gm_tpl9jr09voqi3gh_s[] = {NULL, NULL};
const gm_spec *const gm_tpla6rojfclgc54_s[] = {NULL};
const gm_spec *const gm_tpla74als5inv2i_s[] = {NULL};
const gm_spec *const gm_tplad75mid9f0qe_s[] = {NULL};
const gm_spec *const gm_tplak3m2u7csc51_s[] = {NULL};
const gm_spec *const gm_tplav4294nbj9c7_s[] = {NULL};
const gm_spec *const gm_tplb05kqqtmbu7v_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplb4rog3tmrj9n_s[] = {NULL, NULL};
const gm_spec *const gm_tplbhr53qk9g6ch_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplbk1k026jl879_s[] = {NULL, NULL};
const gm_spec *const gm_tplblrluopde8aq_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplcmg4ao6sfu3m_s[] = {NULL};
const gm_spec *const gm_tplcs33nfcb37s3_s[] = {NULL, NULL};
const gm_spec *const gm_tplcs4vcik4uqk1_s[] = {NULL, NULL};
const gm_spec *const gm_tpld0t14m1fld0p_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpld1ficc6ikf1e_s[] = {NULL};
const gm_spec *const gm_tpld8p6jllbv5ar_s[] = {NULL, NULL};
const gm_spec *const gm_tpldm0f92v61rgi_s[] = {NULL};
const gm_spec *const gm_tpldu1003b7br77_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpldumo4kdlpj8p_s[] = {NULL, NULL};
const gm_spec *const gm_tpldvhfe50cnb69_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tple4tgekhme8ch_s[] = {NULL};
const gm_spec *const gm_tplearne4k3u61l_s[] = {NULL, NULL};
const gm_spec *const gm_tpleiji4s5drk3o_s[] = {NULL, &(gm_spec){32, 0, 0, 1, 0, 1, 0u, -1}, &(gm_spec){32, 0, 0, 1, 0, 1, 0u, -1}, NULL};
const gm_spec *const gm_tplf13m40qk0qd0_s[] = {NULL};
const gm_spec *const gm_tplf2fho9tvid0p_s[] = {NULL};
const gm_spec *const gm_tplf6hbp7abojsd_s[] = {NULL, NULL};
const gm_spec *const gm_tplfb67h0nat3pe_s[] = {NULL};
const gm_spec *const gm_tplgeqcgpvi6n7p_s[] = {NULL};
const gm_spec *const gm_tplh0qrll9idrlf_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplh2sse9mocm92_s[] = {NULL, NULL};
const gm_spec *const gm_tplhghj93ore8u2_s[] = {NULL};
const gm_spec *const gm_tplhhuh415jqli4_s[] = {NULL, NULL};
const gm_spec *const gm_tplhp4k6h527j3k_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpli2vu74n9ss6f_s[] = {NULL};
const gm_spec *const gm_tpli4rfoi75onhj_s[] = {NULL, NULL};
const gm_spec *const gm_tplie81jau63n6g_s[] = {NULL};
const gm_spec *const gm_tplim7pg0q4u4tg_s[] = {NULL};
const gm_spec *const gm_tplj6cku46nvkj5_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplk34ojqiaho84_s[] = {NULL};
const gm_spec *const gm_tplk6g6bjh5rkat_s[] = {NULL};
const gm_spec *const gm_tplk7f3hoqrengc_s[] = {NULL};
const gm_spec *const gm_tplk7hjamhd5jcl_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplkr4062p8a8bi_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpll0miub09aaq7_s[] = {NULL};
const gm_spec *const gm_tpll60ng9eo3ai8_s[] = {NULL};
const gm_spec *const gm_tpllbu1ke0v3v7a_s[] = {NULL, NULL};
const gm_spec *const gm_tpllcp8fo2sqc1r_s[] = {NULL, NULL};
const gm_spec *const gm_tpllg65m2i6jvjk_s[] = {NULL, NULL};
const gm_spec *const gm_tplli6rlvq5vnvb_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplmf3sceb1v6sh_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplmn77qas0g7s4_s[] = {NULL};
const gm_spec *const gm_tplmr0a02ecbaom_s[] = {&(gm_spec){32, 0, 0, 1, 0, 1, 0u, -1}};
const gm_spec *const gm_tplmt4a97qd5cta_s[] = {NULL, NULL};
const gm_spec *const gm_tplnitaca1dp5li_s[] = {NULL, NULL};
const gm_spec *const gm_tplnnqg0hvtcqac_s[] = {NULL};
const gm_spec *const gm_tplnqad0r40bfej_s[] = {NULL};
const gm_spec *const gm_tplo0mu7g2i23e8_s[] = {NULL};
const gm_spec *const gm_tplog5nd1gr7f5k_s[] = {NULL};
const gm_spec *const gm_tplomf18g3j9if3_s[] = {NULL};
const gm_spec *const gm_tplotas2madniqp_s[] = {NULL};
const gm_spec *const gm_tplp7srseh4nakh_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplpkv0id9984vo_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplplkqcb01ocrd_s[] = {NULL};
const gm_spec *const gm_tplpsmnsqmt7n3e_s[] = {NULL};
const gm_spec *const gm_tplq12pt4e53uj3_s[] = {NULL, NULL};
const gm_spec *const gm_tplq85e99v067d0_s[] = {NULL};
const gm_spec *const gm_tplqp3jlt332oq5_s[] = {NULL};
const gm_spec *const gm_tplr869c1s382eh_s[] = {NULL, NULL};
const gm_spec *const gm_tplrgtnfea81qcj_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplrhbup8oj2moh_s[] = {NULL};
const gm_spec *const gm_tplrkvt0j8tqlqg_s[] = {NULL};
const gm_spec *const gm_tplrmkc8hrdtbfh_s[] = {NULL};
const gm_spec *const gm_tpls3402qmr7otb_s[] = {NULL, NULL};
const gm_spec *const gm_tplsgc0lnghs9b6_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplsh15opdodgmp_s[] = {NULL, NULL};
const gm_spec *const gm_tplsrmv18emggok_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplstvathjp5opl_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplt524tdio8698_s[] = {NULL};
const gm_spec *const gm_tplthb0oue219bq_s[] = {NULL, NULL};
const gm_spec *const gm_tpltl0rfkesf8ms_s[] = {NULL, NULL};
const gm_spec *const gm_tplto3kksb9sot8_s[] = {NULL};
const gm_spec *const gm_tpltvrl7dp7h9m1_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplu0rdj3ds7u0l_s[] = {NULL, NULL};
const gm_spec *const gm_tplu9uohqqitldd_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplvc9hnrt45n6d_s[] = {NULL, NULL};
const gm_spec *const gm_tplvkvnlb2orh55_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplvps26ts7s25j_s[] = {NULL};
const gm_spec *const gm_tplvvic2bq8a97l_s[] = {NULL, &(gm_spec){32, 0, 0, 0, 1, 2, 4u, -1}};
const gm_tmpl gm_tpl016q9eabhmjs = {8u, gm_tpl016q9eabhmjs_p, gm_tpl016q9eabhmjs_i, gm_tpl016q9eabhmjs_s};
const gm_tmpl gm_tpl0dd4lq7ke94q = {5u, gm_tpl0dd4lq7ke94q_p, gm_tpl0dd4lq7ke94q_i, gm_tpl0dd4lq7ke94q_s};
const gm_tmpl gm_tpl0elencma14kh = {1u, gm_tpl0elencma14kh_p, gm_tpl0elencma14kh_i, gm_tpl0elencma14kh_s};
const gm_tmpl gm_tpl0j5bgvjcbn0u = {2u, gm_tpl0j5bgvjcbn0u_p, gm_tpl0j5bgvjcbn0u_i, gm_tpl0j5bgvjcbn0u_s};
const gm_tmpl gm_tpl10tenob4hk5k = {2u, gm_tpl10tenob4hk5k_p, gm_tpl10tenob4hk5k_i, gm_tpl10tenob4hk5k_s};
const gm_tmpl gm_tpl128vde47jcsu = {1u, gm_tpl128vde47jcsu_p, gm_tpl128vde47jcsu_i, gm_tpl128vde47jcsu_s};
const gm_tmpl gm_tpl1f5t4gadpj5n = {1u, gm_tpl1f5t4gadpj5n_p, gm_tpl1f5t4gadpj5n_i, gm_tpl1f5t4gadpj5n_s};
const gm_tmpl gm_tpl1ige45obm306 = {2u, gm_tpl1ige45obm306_p, gm_tpl1ige45obm306_i, gm_tpl1ige45obm306_s};
const gm_tmpl gm_tpl1rfj3tqlepqo = {1u, gm_tpl1rfj3tqlepqo_p, gm_tpl1rfj3tqlepqo_i, gm_tpl1rfj3tqlepqo_s};
const gm_tmpl gm_tpl2n8jqp2rhn52 = {2u, gm_tpl2n8jqp2rhn52_p, gm_tpl2n8jqp2rhn52_i, gm_tpl2n8jqp2rhn52_s};
const gm_tmpl gm_tpl3m6tjsa4flq8 = {1u, gm_tpl3m6tjsa4flq8_p, gm_tpl3m6tjsa4flq8_i, gm_tpl3m6tjsa4flq8_s};
const gm_tmpl gm_tpl3sg21sl0o56d = {1u, gm_tpl3sg21sl0o56d_p, gm_tpl3sg21sl0o56d_i, gm_tpl3sg21sl0o56d_s};
const gm_tmpl gm_tpl3skngiao4gkl = {1u, gm_tpl3skngiao4gkl_p, gm_tpl3skngiao4gkl_i, gm_tpl3skngiao4gkl_s};
const gm_tmpl gm_tpl4js09etrrdbl = {5u, gm_tpl4js09etrrdbl_p, gm_tpl4js09etrrdbl_i, gm_tpl4js09etrrdbl_s};
const gm_tmpl gm_tpl57akedje4fqc = {2u, gm_tpl57akedje4fqc_p, gm_tpl57akedje4fqc_i, gm_tpl57akedje4fqc_s};
const gm_tmpl gm_tpl5ikuibflsuu2 = {1u, gm_tpl5ikuibflsuu2_p, gm_tpl5ikuibflsuu2_i, gm_tpl5ikuibflsuu2_s};
const gm_tmpl gm_tpl5ldtdub2029b = {3u, gm_tpl5ldtdub2029b_p, gm_tpl5ldtdub2029b_i, gm_tpl5ldtdub2029b_s};
const gm_tmpl gm_tpl5opkscth21e3 = {3u, gm_tpl5opkscth21e3_p, gm_tpl5opkscth21e3_i, gm_tpl5opkscth21e3_s};
const gm_tmpl gm_tpl5rd4283boomi = {1u, gm_tpl5rd4283boomi_p, gm_tpl5rd4283boomi_i, gm_tpl5rd4283boomi_s};
const gm_tmpl gm_tpl5uqj3jbiq5f0 = {1u, gm_tpl5uqj3jbiq5f0_p, gm_tpl5uqj3jbiq5f0_i, gm_tpl5uqj3jbiq5f0_s};
const gm_tmpl gm_tpl5vbp9fc0mpc1 = {1u, gm_tpl5vbp9fc0mpc1_p, gm_tpl5vbp9fc0mpc1_i, gm_tpl5vbp9fc0mpc1_s};
const gm_tmpl gm_tpl6lpvgmmqlalm = {1u, gm_tpl6lpvgmmqlalm_p, gm_tpl6lpvgmmqlalm_i, gm_tpl6lpvgmmqlalm_s};
const gm_tmpl gm_tpl74dmth5ruhtv = {1u, gm_tpl74dmth5ruhtv_p, gm_tpl74dmth5ruhtv_i, gm_tpl74dmth5ruhtv_s};
const gm_tmpl gm_tpl7avuc618ph2c = {1u, gm_tpl7avuc618ph2c_p, gm_tpl7avuc618ph2c_i, gm_tpl7avuc618ph2c_s};
const gm_tmpl gm_tpl7ll3166bkl17 = {2u, gm_tpl7ll3166bkl17_p, gm_tpl7ll3166bkl17_i, gm_tpl7ll3166bkl17_s};
const gm_tmpl gm_tpl7m8md9j81p2p = {1u, gm_tpl7m8md9j81p2p_p, gm_tpl7m8md9j81p2p_i, gm_tpl7m8md9j81p2p_s};
const gm_tmpl gm_tpl81nh98hgo1rk = {1u, gm_tpl81nh98hgo1rk_p, gm_tpl81nh98hgo1rk_i, gm_tpl81nh98hgo1rk_s};
const gm_tmpl gm_tpl8eifhruu514e = {1u, gm_tpl8eifhruu514e_p, gm_tpl8eifhruu514e_i, gm_tpl8eifhruu514e_s};
const gm_tmpl gm_tpl8g9lchslmbjf = {2u, gm_tpl8g9lchslmbjf_p, gm_tpl8g9lchslmbjf_i, gm_tpl8g9lchslmbjf_s};
const gm_tmpl gm_tpl8ibqu193m6kd = {1u, gm_tpl8ibqu193m6kd_p, gm_tpl8ibqu193m6kd_i, gm_tpl8ibqu193m6kd_s};
const gm_tmpl gm_tpl8mdj3nc4lpjv = {1u, gm_tpl8mdj3nc4lpjv_p, gm_tpl8mdj3nc4lpjv_i, gm_tpl8mdj3nc4lpjv_s};
const gm_tmpl gm_tpl8nvimfep33sn = {2u, gm_tpl8nvimfep33sn_p, gm_tpl8nvimfep33sn_i, gm_tpl8nvimfep33sn_s};
const gm_tmpl gm_tpl9aakii48cq8t = {2u, gm_tpl9aakii48cq8t_p, gm_tpl9aakii48cq8t_i, gm_tpl9aakii48cq8t_s};
const gm_tmpl gm_tpl9ft3vu1e30uh = {1u, gm_tpl9ft3vu1e30uh_p, gm_tpl9ft3vu1e30uh_i, gm_tpl9ft3vu1e30uh_s};
const gm_tmpl gm_tpl9jr09voqi3gh = {2u, gm_tpl9jr09voqi3gh_p, gm_tpl9jr09voqi3gh_i, gm_tpl9jr09voqi3gh_s};
const gm_tmpl gm_tpla0dc0a9b9i8b = {1u, gm_tpla0dc0a9b9i8b_p, gm_tpla0dc0a9b9i8b_i, gm_tpla0dc0a9b9i8b_s};
const gm_tmpl gm_tplahe2bplk207i = {3u, gm_tplahe2bplk207i_p, gm_tplahe2bplk207i_i, gm_tplahe2bplk207i_s};
const gm_tmpl gm_tplalgvrfo85soq = {1u, gm_tplalgvrfo85soq_p, gm_tplalgvrfo85soq_i, gm_tplalgvrfo85soq_s};
const gm_tmpl gm_tplb65vbfi8ip90 = {2u, gm_tplb65vbfi8ip90_p, gm_tplb65vbfi8ip90_i, gm_tplb65vbfi8ip90_s};
const gm_tmpl gm_tplbn5t5stpvru2 = {1u, gm_tplbn5t5stpvru2_p, gm_tplbn5t5stpvru2_i, gm_tplbn5t5stpvru2_s};
const gm_tmpl gm_tplbp75knfmjbql = {1u, gm_tplbp75knfmjbql_p, gm_tplbp75knfmjbql_i, gm_tplbp75knfmjbql_s};
const gm_tmpl gm_tplc8kkdoja48ii = {3u, gm_tplc8kkdoja48ii_p, gm_tplc8kkdoja48ii_i, gm_tplc8kkdoja48ii_s};
const gm_tmpl gm_tplc90dj04km0n5 = {2u, gm_tplc90dj04km0n5_p, gm_tplc90dj04km0n5_i, gm_tplc90dj04km0n5_s};
const gm_tmpl gm_tplca6pmroagoou = {3u, gm_tplca6pmroagoou_p, gm_tplca6pmroagoou_i, gm_tplca6pmroagoou_s};
const gm_tmpl gm_tplcn6kjl2krl42 = {6u, gm_tplcn6kjl2krl42_p, gm_tplcn6kjl2krl42_i, gm_tplcn6kjl2krl42_s};
const gm_tmpl gm_tplcpt7hf5iscqd = {1u, gm_tplcpt7hf5iscqd_p, gm_tplcpt7hf5iscqd_i, gm_tplcpt7hf5iscqd_s};
const gm_tmpl gm_tplcre592qvlrqu = {2u, gm_tplcre592qvlrqu_p, gm_tplcre592qvlrqu_i, gm_tplcre592qvlrqu_s};
const gm_tmpl gm_tpldpt1hqga90r2 = {2u, gm_tpldpt1hqga90r2_p, gm_tpldpt1hqga90r2_i, gm_tpldpt1hqga90r2_s};
const gm_tmpl gm_tplds37t0q7le95 = {2u, gm_tplds37t0q7le95_p, gm_tplds37t0q7le95_i, gm_tplds37t0q7le95_s};
const gm_tmpl gm_tples1m1m9iv6b0 = {6u, gm_tples1m1m9iv6b0_p, gm_tples1m1m9iv6b0_i, gm_tples1m1m9iv6b0_s};
const gm_tmpl gm_tplf13m40qk0qd0 = {1u, gm_tplf13m40qk0qd0_p, gm_tplf13m40qk0qd0_i, gm_tplf13m40qk0qd0_s};
const gm_tmpl gm_tplf4oacobin5qk = {1u, gm_tplf4oacobin5qk_p, gm_tplf4oacobin5qk_i, gm_tplf4oacobin5qk_s};
const gm_tmpl gm_tplf96v1giopohr = {1u, gm_tplf96v1giopohr_p, gm_tplf96v1giopohr_i, gm_tplf96v1giopohr_s};
const gm_tmpl gm_tplfqk35ejq39la = {3u, gm_tplfqk35ejq39la_p, gm_tplfqk35ejq39la_i, gm_tplfqk35ejq39la_s};
const gm_tmpl gm_tplg21ilonldhva = {2u, gm_tplg21ilonldhva_p, gm_tplg21ilonldhva_i, gm_tplg21ilonldhva_s};
const gm_tmpl gm_tplgqr018o660ue = {1u, gm_tplgqr018o660ue_p, gm_tplgqr018o660ue_i, gm_tplgqr018o660ue_s};
const gm_tmpl gm_tplh7ffbsfnitkh = {2u, gm_tplh7ffbsfnitkh_p, gm_tplh7ffbsfnitkh_i, gm_tplh7ffbsfnitkh_s};
const gm_tmpl gm_tplhghj93ore8u2 = {1u, gm_tplhghj93ore8u2_p, gm_tplhghj93ore8u2_i, gm_tplhghj93ore8u2_s};
const gm_tmpl gm_tplhn9hprqs819d = {1u, gm_tplhn9hprqs819d_p, gm_tplhn9hprqs819d_i, gm_tplhn9hprqs819d_s};
const gm_tmpl gm_tplhonv8g349dv9 = {1u, gm_tplhonv8g349dv9_p, gm_tplhonv8g349dv9_i, gm_tplhonv8g349dv9_s};
const gm_tmpl gm_tplhr052mejl71h = {2u, gm_tplhr052mejl71h_p, gm_tplhr052mejl71h_i, gm_tplhr052mejl71h_s};
const gm_tmpl gm_tpli0tmonaamd45 = {1u, gm_tpli0tmonaamd45_p, gm_tpli0tmonaamd45_i, gm_tpli0tmonaamd45_s};
const gm_tmpl gm_tplibfhnj0illo7 = {2u, gm_tplibfhnj0illo7_p, gm_tplibfhnj0illo7_i, gm_tplibfhnj0illo7_s};
const gm_tmpl gm_tpliufjdlri3svp = {2u, gm_tpliufjdlri3svp_p, gm_tpliufjdlri3svp_i, gm_tpliufjdlri3svp_s};
const gm_tmpl gm_tplj92mk62u70db = {1u, gm_tplj92mk62u70db_p, gm_tplj92mk62u70db_i, gm_tplj92mk62u70db_s};
const gm_tmpl gm_tplja7aur1oiv70 = {2u, gm_tplja7aur1oiv70_p, gm_tplja7aur1oiv70_i, gm_tplja7aur1oiv70_s};
const gm_tmpl gm_tpljcso3h5g4o29 = {1u, gm_tpljcso3h5g4o29_p, gm_tpljcso3h5g4o29_i, gm_tpljcso3h5g4o29_s};
const gm_tmpl gm_tpljicvo0ni8aba = {1u, gm_tpljicvo0ni8aba_p, gm_tpljicvo0ni8aba_i, gm_tpljicvo0ni8aba_s};
const gm_tmpl gm_tpljp2husef3b2l = {1u, gm_tpljp2husef3b2l_p, gm_tpljp2husef3b2l_i, gm_tpljp2husef3b2l_s};
const gm_tmpl gm_tpljs50k2mcuqeo = {2u, gm_tpljs50k2mcuqeo_p, gm_tpljs50k2mcuqeo_i, gm_tpljs50k2mcuqeo_s};
const gm_tmpl gm_tpljubfenqh4454 = {1u, gm_tpljubfenqh4454_p, gm_tpljubfenqh4454_i, gm_tpljubfenqh4454_s};
const gm_tmpl gm_tplk0jab62rgl3v = {1u, gm_tplk0jab62rgl3v_p, gm_tplk0jab62rgl3v_i, gm_tplk0jab62rgl3v_s};
const gm_tmpl gm_tplk1botso018is = {1u, gm_tplk1botso018is_p, gm_tplk1botso018is_i, gm_tplk1botso018is_s};
const gm_tmpl gm_tplkjc5mpc5i80h = {2u, gm_tplkjc5mpc5i80h_p, gm_tplkjc5mpc5i80h_i, gm_tplkjc5mpc5i80h_s};
const gm_tmpl gm_tplkucr7969socr = {1u, gm_tplkucr7969socr_p, gm_tplkucr7969socr_i, gm_tplkucr7969socr_s};
const gm_tmpl gm_tpll6udkhd3c609 = {1u, gm_tpll6udkhd3c609_p, gm_tpll6udkhd3c609_i, gm_tpll6udkhd3c609_s};
const gm_tmpl gm_tpllhakq7glhf9r = {2u, gm_tpllhakq7glhf9r_p, gm_tpllhakq7glhf9r_i, gm_tpllhakq7glhf9r_s};
const gm_tmpl gm_tpllpopiint29pt = {5u, gm_tpllpopiint29pt_p, gm_tpllpopiint29pt_i, gm_tpllpopiint29pt_s};
const gm_tmpl gm_tplm02t0g7r3hdp = {1u, gm_tplm02t0g7r3hdp_p, gm_tplm02t0g7r3hdp_i, gm_tplm02t0g7r3hdp_s};
const gm_tmpl gm_tplm4g02ceml4qq = {1u, gm_tplm4g02ceml4qq_p, gm_tplm4g02ceml4qq_i, gm_tplm4g02ceml4qq_s};
const gm_tmpl gm_tplm6qp3tlbq28j = {1u, gm_tplm6qp3tlbq28j_p, gm_tplm6qp3tlbq28j_i, gm_tplm6qp3tlbq28j_s};
const gm_tmpl gm_tplm8j5ofcfkkns = {2u, gm_tplm8j5ofcfkkns_p, gm_tplm8j5ofcfkkns_i, gm_tplm8j5ofcfkkns_s};
const gm_tmpl gm_tplmo1fik79j6ea = {1u, gm_tplmo1fik79j6ea_p, gm_tplmo1fik79j6ea_i, gm_tplmo1fik79j6ea_s};
const gm_tmpl gm_tplmsd0sfgf2v66 = {2u, gm_tplmsd0sfgf2v66_p, gm_tplmsd0sfgf2v66_i, gm_tplmsd0sfgf2v66_s};
const gm_tmpl gm_tpln1v8trj6qtuv = {2u, gm_tpln1v8trj6qtuv_p, gm_tpln1v8trj6qtuv_i, gm_tpln1v8trj6qtuv_s};
const gm_tmpl gm_tpln4t9g9do4qg7 = {2u, gm_tpln4t9g9do4qg7_p, gm_tpln4t9g9do4qg7_i, gm_tpln4t9g9do4qg7_s};
const gm_tmpl gm_tplncm14tpa4cdg = {3u, gm_tplncm14tpa4cdg_p, gm_tplncm14tpa4cdg_i, gm_tplncm14tpa4cdg_s};
const gm_tmpl gm_tplnmm43n0jmcod = {1u, gm_tplnmm43n0jmcod_p, gm_tplnmm43n0jmcod_i, gm_tplnmm43n0jmcod_s};
const gm_tmpl gm_tplnr3ridveqobn = {1u, gm_tplnr3ridveqobn_p, gm_tplnr3ridveqobn_i, gm_tplnr3ridveqobn_s};
const gm_tmpl gm_tplnr9pmjldkl35 = {2u, gm_tplnr9pmjldkl35_p, gm_tplnr9pmjldkl35_i, gm_tplnr9pmjldkl35_s};
const gm_tmpl gm_tplo0mu7g2i23e8 = {1u, gm_tplo0mu7g2i23e8_p, gm_tplo0mu7g2i23e8_i, gm_tplo0mu7g2i23e8_s};
const gm_tmpl gm_tplo2fstigc8bcf = {5u, gm_tplo2fstigc8bcf_p, gm_tplo2fstigc8bcf_i, gm_tplo2fstigc8bcf_s};
const gm_tmpl gm_tplo4mr4l55q97r = {2u, gm_tplo4mr4l55q97r_p, gm_tplo4mr4l55q97r_i, gm_tplo4mr4l55q97r_s};
const gm_tmpl gm_tplogtdrvl783rp = {3u, gm_tplogtdrvl783rp_p, gm_tplogtdrvl783rp_i, gm_tplogtdrvl783rp_s};
const gm_tmpl gm_tploh8l9phm91d3 = {1u, gm_tploh8l9phm91d3_p, gm_tploh8l9phm91d3_i, gm_tploh8l9phm91d3_s};
const gm_tmpl gm_tploik9nhlf98dm = {3u, gm_tploik9nhlf98dm_p, gm_tploik9nhlf98dm_i, gm_tploik9nhlf98dm_s};
const gm_tmpl gm_tplopmhgmch9jsj = {1u, gm_tplopmhgmch9jsj_p, gm_tplopmhgmch9jsj_i, gm_tplopmhgmch9jsj_s};
const gm_tmpl gm_tplp0abp7005sqm = {4u, gm_tplp0abp7005sqm_p, gm_tplp0abp7005sqm_i, gm_tplp0abp7005sqm_s};
const gm_tmpl gm_tplp6jg18c6b0t9 = {3u, gm_tplp6jg18c6b0t9_p, gm_tplp6jg18c6b0t9_i, gm_tplp6jg18c6b0t9_s};
const gm_tmpl gm_tplp8bm1idobgcj = {1u, gm_tplp8bm1idobgcj_p, gm_tplp8bm1idobgcj_i, gm_tplp8bm1idobgcj_s};
const gm_tmpl gm_tplpfv6kueslks8 = {4u, gm_tplpfv6kueslks8_p, gm_tplpfv6kueslks8_i, gm_tplpfv6kueslks8_s};
const gm_tmpl gm_tplpqhpj0im1h7j = {1u, gm_tplpqhpj0im1h7j_p, gm_tplpqhpj0im1h7j_i, gm_tplpqhpj0im1h7j_s};
const gm_tmpl gm_tplprl3f63vi5u6 = {3u, gm_tplprl3f63vi5u6_p, gm_tplprl3f63vi5u6_i, gm_tplprl3f63vi5u6_s};
const gm_tmpl gm_tplqijsf4gm2gj7 = {2u, gm_tplqijsf4gm2gj7_p, gm_tplqijsf4gm2gj7_i, gm_tplqijsf4gm2gj7_s};
const gm_tmpl gm_tplqipe054or34v = {1u, gm_tplqipe054or34v_p, gm_tplqipe054or34v_i, gm_tplqipe054or34v_s};
const gm_tmpl gm_tplqk3ejs6j0ne5 = {2u, gm_tplqk3ejs6j0ne5_p, gm_tplqk3ejs6j0ne5_i, gm_tplqk3ejs6j0ne5_s};
const gm_tmpl gm_tplqm5shuhajt4a = {1u, gm_tplqm5shuhajt4a_p, gm_tplqm5shuhajt4a_i, gm_tplqm5shuhajt4a_s};
const gm_tmpl gm_tplr2r8ntvc497l = {1u, gm_tplr2r8ntvc497l_p, gm_tplr2r8ntvc497l_i, gm_tplr2r8ntvc497l_s};
const gm_tmpl gm_tplr658bpp0dnar = {3u, gm_tplr658bpp0dnar_p, gm_tplr658bpp0dnar_i, gm_tplr658bpp0dnar_s};
const gm_tmpl gm_tplrh70572i8ko0 = {1u, gm_tplrh70572i8ko0_p, gm_tplrh70572i8ko0_i, gm_tplrh70572i8ko0_s};
const gm_tmpl gm_tpls19nuda8st36 = {1u, gm_tpls19nuda8st36_p, gm_tpls19nuda8st36_i, gm_tpls19nuda8st36_s};
const gm_tmpl gm_tpls4ecclriepmb = {2u, gm_tpls4ecclriepmb_p, gm_tpls4ecclriepmb_i, gm_tpls4ecclriepmb_s};
const gm_tmpl gm_tpls6dj3unub5ff = {2u, gm_tpls6dj3unub5ff_p, gm_tpls6dj3unub5ff_i, gm_tpls6dj3unub5ff_s};
const gm_tmpl gm_tpls8abg4ls1vh6 = {2u, gm_tpls8abg4ls1vh6_p, gm_tpls8abg4ls1vh6_i, gm_tpls8abg4ls1vh6_s};
const gm_tmpl gm_tplsa4s74k8e6ci = {1u, gm_tplsa4s74k8e6ci_p, gm_tplsa4s74k8e6ci_i, gm_tplsa4s74k8e6ci_s};
const gm_tmpl gm_tplsvom444tkjq2 = {2u, gm_tplsvom444tkjq2_p, gm_tplsvom444tkjq2_i, gm_tplsvom444tkjq2_s};
const gm_tmpl gm_tplt1si3io9mdpe = {4u, gm_tplt1si3io9mdpe_p, gm_tplt1si3io9mdpe_i, gm_tplt1si3io9mdpe_s};
const gm_tmpl gm_tplt2f11tnnmi9m = {1u, gm_tplt2f11tnnmi9m_p, gm_tplt2f11tnnmi9m_i, gm_tplt2f11tnnmi9m_s};
const gm_tmpl gm_tplt9o3qfo5dqct = {1u, gm_tplt9o3qfo5dqct_p, gm_tplt9o3qfo5dqct_i, gm_tplt9o3qfo5dqct_s};
const gm_tmpl gm_tpltj7umjd53udq = {1u, gm_tpltj7umjd53udq_p, gm_tpltj7umjd53udq_i, gm_tpltj7umjd53udq_s};
const gm_tmpl gm_tplu0ijdfgp8vs3 = {1u, gm_tplu0ijdfgp8vs3_p, gm_tplu0ijdfgp8vs3_i, gm_tplu0ijdfgp8vs3_s};
const gm_tmpl gm_tplu445e39mmi7b = {1u, gm_tplu445e39mmi7b_p, gm_tplu445e39mmi7b_i, gm_tplu445e39mmi7b_s};
const gm_tmpl gm_tplu9uohqqitldd = {3u, gm_tplu9uohqqitldd_p, gm_tplu9uohqqitldd_i, gm_tplu9uohqqitldd_s};
const gm_tmpl gm_tplujvihvrjm2o2 = {2u, gm_tplujvihvrjm2o2_p, gm_tplujvihvrjm2o2_i, gm_tplujvihvrjm2o2_s};
const gm_tmpl gm_tplurleasos6378 = {1u, gm_tplurleasos6378_p, gm_tplurleasos6378_i, gm_tplurleasos6378_s};
const gm_tmpl gm_tplutkid6t0497p = {1u, gm_tplutkid6t0497p_p, gm_tplutkid6t0497p_i, gm_tplutkid6t0497p_s};
const gm_tmpl gm_tplv8tsq846c0lj = {2u, gm_tplv8tsq846c0lj_p, gm_tplv8tsq846c0lj_i, gm_tplv8tsq846c0lj_s};
const gm_tmpl gm_tplvps26ts7s25j = {1u, gm_tplvps26ts7s25j_p, gm_tplvps26ts7s25j_i, gm_tplvps26ts7s25j_s};
const gm_tmpl gm_tplvsi2nj3fl777 = {2u, gm_tplvsi2nj3fl777_p, gm_tplvsi2nj3fl777_i, gm_tplvsi2nj3fl777_s};
const gm_tmpl_piece gm_tpl00rv7vuig9ur_p[] = {{gm_sujqb5peare4g, 5}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl01783i1nc2v3_p[] = {{gm_som0q53jqvjh3, 4}, {gm_s3p0rbs9hc3lg, 1}, {gm_s1b5tn3crejqs, 10}, {gm_svth7kg659g2i, 12}, {gm_sejhkdc432rod, 10}, {gm_s80u5sm4vuf6u, 5}, {gm_sg5gdnrith2i6, 2}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tpl0j5i33et5u62_p[] = {{gm_stmsadvf54k73, 2}, {gm_sg8f7kt1n4uc5, 47}};
const gm_tmpl_piece gm_tpl0lggla435q5r_p[] = {{gm_ss88mk7b1rh87, 17}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl0o2pvt74r1jo_p[] = {{gm_scmupuja2g6ae, 24}, {gm_sp6arm6po2khp, 19}, {gm_sov8mb7nclpkl, 29}, {gm_s57ct9vc6npm4, 6}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl0pva6pvhuq6i_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s2kieedtscsk1, 11}, {gm_stc3e0j0moc2h, 4}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tpl0q3rsndpu857_p[] = {{gm_sh7dg9dli11hk, 49}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl0v0dinrpdv6d_p[] = {{gm_shecus79pkigk, 18}, {gm_sqt8gk1nsci25, 4}};
const gm_tmpl_piece gm_tpl150n44984e0j_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sl3q52ep6aa53, 1}, {gm_sl3q52ep6aa53, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl15v8rvh46nek_p[] = {{gm_svdd37ikql4fk, 44}, {gm_sod9r7r024h9q, 5}};
const gm_tmpl_piece gm_tpl160sil3aago7_p[] = {{gm_s6gnskloov1dv, 14}, {gm_sk4ngmln4b1g3, 20}};
const gm_tmpl_piece gm_tpl1ab83ujsuesa_p[] = {{gm_sfpradjdtiuev, 10}, {gm_sao4mumvadoct, 3}, {gm_s6edv34i5303h, 14}, {gm_sao4mumvadoct, 3}, {gm_sb3m1tn1btt4p, 8}, {gm_si36esftccfoa, 31}, {gm_suc8j26sg964k, 4}, {gm_sg5gdnrith2i6, 2}, {gm_s445l04715lt3, 36}, {gm_sfoqp2c3ao1a0, 8}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl1g7tc1f10noh_p[] = {{gm_sbfc2b8kquvq8, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl1irt5kietk82_p[] = {{gm_ss3tu1f38tkcj, 5}, {gm_sjfdnh735o7f8, 4}, {gm_srv4dcfccuset, 2}, {gm_sujpen8u5kmon, 9}, {gm_sba439nre06r4, 5}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl1pfe6dsac6dr_p[] = {{gm_sii138mtijnlu, 31}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tpl29pahnav2feq_p[] = {{gm_stkm2m8f3okk8, 17}, {gm_s99ll9oc7rh5u, 14}, {gm_s4s1nl0uacdl1, 21}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl3052vn0bjbcl_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sggm36eg9tkga, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl3072uo9s1dtn_p[] = {{gm_s5pra70i8o734, 13}, {gm_s08dcqdp58r5f, 2}, {gm_s1d673tn03i3r, 4}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tpl3cldid2v21cr_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_soaukr1udufqk, 18}, {gm_s6vstugpp3ivo, 57}};
const gm_tmpl_piece gm_tpl3d8co85so73o_p[] = {{gm_s3ndsddjcvskd, 2}};
const gm_tmpl_piece gm_tpl4aenjc55fjmk_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sh9c5r5cfvvh4, 31}, {gm_s1asl1e1tvb0k, 1}, {gm_s7o8jjfu3gn58, 14}, {gm_snrto1ppd4v61, 12}};
const gm_tmpl_piece gm_tpl4bpbmadpmu1i_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s39mljh669qgl, 1}, {gm_s39mljh669qgl, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl4g1h0tr3apfi_p[] = {{gm_sgh1o65rai9bu, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl4s7g8d4v4djl_p[] = {{gm_su5bsj1nioctr, 21}, {gm_skfo9c0nr3nrd, 49}};
const gm_tmpl_piece gm_tpl4vjhulqo9e1j_p[] = {{gm_sf9a2kg3eo1gs, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl500h9j75csqa_p[] = {{gm_scnb9tl13g4lt, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl55mhnmub0ffl_p[] = {{gm_srk8hgivpmv60, 17}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl59r7h6035548_p[] = {{gm_svu4pa4qq20q7, 5}, {gm_sfdbfrv46lihd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5qgrl10qvakk_p[] = {{gm_sqadouunp729f, 66}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl606t7k5n88ss_p[] = {{gm_s6lr92ekld44s, 12}, {gm_s966nqk7bt67q, 18}, {gm_sjfrmur8rvp24, 33}};
const gm_tmpl_piece gm_tpl68ptcev1olm6_p[] = {{gm_s54i43u46bmip, 2}, {gm_s3p0rbs9hc3lg, 1}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl6fas3mugop2g_p[] = {{gm_sn57mt8igjdaa, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl6ou7bec1fkae_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sl0kpeuro9al4, 22}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl729pobd112ab_p[] = {{gm_srb6jo7bihtpb, 13}, {gm_sk754mj3p1el6, 1}, {gm_s6jlko9gsl7im, 25}, {gm_sub4382v1jjgm, 8}, {gm_s1o4icq3bp9ot, 30}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tpl7fidi6dd68n3_p[] = {{gm_s1g69u68g0ra5, 2}, {gm_scq68dvp20iat, 37}};
const gm_tmpl_piece gm_tpl7q5nkhpklqbs_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_shvsrhoqiq5c3, 31}, {gm_sbpq7bsks48nf, 20}};
const gm_tmpl_piece gm_tpl7vtkjsp2pa8b_p[] = {{gm_sj6ih18t5qqaf, 35}, {gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_s76ovr591an92, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl8eifhruu514e_p[] = {{gm_s0r71f5repum2, 20}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl91a2oiuc6ot7_p[] = {{gm_stmsadvf54k73, 2}, {gm_s36eqnq31lemp, 28}, {gm_s96bbamhk00af, 28}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl98etevndg0cj_p[] = {{gm_so9fi6r28770a, 2}, {gm_s338jbcmhh92n, 19}};
const gm_tmpl_piece gm_tpl9j9ok1j4nn18_p[] = {{gm_smooaouqmm8dj, 1}, {gm_sjltai3b82h79, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl9l4fqsojrjsa_p[] = {{gm_sehat3g6ic3fn, 49}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl9pelssvuodft_p[] = {{gm_sba10rrt65cq4, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpla9stdteeiicv_p[] = {{gm_sciqh24mne54a, 3}, {gm_sfad5qbegckoi, 27}};
const gm_tmpl_piece gm_tplamm5t71udd8k_p[] = {{gm_s5gkjub7hejc1, 8}, {gm_s2aj89r6sdims, 27}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplaqps986okebj_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sfg8mkf2826qa, 4}, {gm_sqrjr8qjf37v8, 16}};
const gm_tmpl_piece gm_tplb86aokjj8d2b_p[] = {{gm_sp6eh19rmca8b, 35}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplbbopfj3f21eb_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplbgu1ah9e6d87_p[] = {{gm_s50pmptf3idds, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplbnt4jnaihcvu_p[] = {{gm_s1idibqkta392, 6}, {gm_sfsrjkeonr0ad, 50}};
const gm_tmpl_piece gm_tplbntf5vbeo67s_p[] = {{gm_so31suo0f62pk, 12}, {gm_sk754mj3p1el6, 1}, {gm_s6jlko9gsl7im, 25}, {gm_sub4382v1jjgm, 8}, {gm_s09fhtm8l4rep, 3}};
const gm_tmpl_piece gm_tplbntllbe37f81_p[] = {{gm_sduk7s8m3amo6, 11}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplccs2j0kgin1q_p[] = {{gm_snbque26o7lbi, 6}, {gm_s3p0rbs9hc3lg, 1}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplcd6nl7u265qf_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sf11q243llaq5, 32}, {gm_s1asl1e1tvb0k, 1}, {gm_s6qvm08vrap69, 3}, {gm_s0rf6vfaape8f, 68}};
const gm_tmpl_piece gm_tplcilp3mvhfo4n_p[] = {{gm_s4nddosr4taav, 4}, {gm_sufk3vqnaden1, 2}};
const gm_tmpl_piece gm_tplcre592qvlrqu_p[] = {{gm_sv61f25m0b9gs, 3}, {gm_sl3q52ep6aa53, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplcu2s09ea4ipp_p[] = {{gm_slpjnnki5g0r0, 24}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplcu4ld9ff7fqv_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_smh12ad93nju6, 44}, {gm_s23t712hkqlmp, 4}, {gm_smooaouqmm8dj, 1}, {gm_svv7om4nubgua, 21}, {gm_si3gl13ja6i29, 6}};
const gm_tmpl_piece gm_tpldg1m204qb08c_p[] = {{gm_sdtjos7av9cn7, 21}, {gm_sldjvqvpa1t8p, 15}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpldpt1hqga90r2_p[] = {{gm_s75snq6p722c8, 18}, {gm_sqqrk03ftms50, 117}, {gm_suucd16gc847a, 9}};
const gm_tmpl_piece gm_tpldqr3c69jgnqi_p[] = {{gm_sql9r2b8fvivt, 9}, {gm_s0eudsv4chfi5, 43}};
const gm_tmpl_piece gm_tpldtv4ooqtkvgm_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s03pmf867dcsr, 1}};
const gm_tmpl_piece gm_tple23ed5kepfqi_p[] = {{gm_s3kb1co7e63ka, 36}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tple7l1inipu3bb_p[] = {{gm_sdpmg51hc7l8e, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplfe53mjoakni4_p[] = {{gm_sat7ifv94mb2p, 39}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplfm1jmgsrn2ua_p[] = {{gm_se4r520bkfair, 17}, {gm_sav0q47tkm7j2, 19}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplft0gl34gb7ed_p[] = {{gm_sj5itstenu9mg, 11}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplg4866gcgr837_p[] = {{gm_sor30tetra4nt, 4}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplg4k0uitmfhf0_p[] = {{gm_siamquc19uikr, 1}, {gm_sl4ilt8nbcp28, 14}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplg7ta3eq2mntt_p[] = {{gm_s6nvt2r5tjr5j, 15}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplgfhhtcka09o4_p[] = {{gm_sv7ptc4il3v0u, 14}, {gm_srefpimq1sas7, 3}, {gm_sno069vrt5g9q, 3}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tplgjeridtvkml4_p[] = {{gm_sq44fbs78td4m, 32}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplgqohfqetaph7_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_si7qrooamq5ei, 25}};
const gm_tmpl_piece gm_tplgs2l60s65hm3_p[] = {{gm_sio9tu2ig98ap, 20}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplgt6vkfjdh8cd_p[] = {{gm_sc4uc8von90he, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplh2em7r1dmffm_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s52n7ji3kulf2, 28}};
const gm_tmpl_piece gm_tplh7ffbsfnitkh_p[] = {{gm_shsifme8hcenm, 16}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplj6ss1j7sgouf_p[] = {{gm_s7f8bb20dn4gg, 20}, {gm_s7nnecs6i9eki, 40}};
const gm_tmpl_piece gm_tplj9vh1qm5m031_p[] = {{gm_s08olofbep0dd, 13}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpljkkf2k2jrgrk_p[] = {{gm_s34hhp1ucrags, 11}, {gm_shi7nidbc64qf, 3}, {gm_spr959sr1jhja, 4}};
const gm_tmpl_piece gm_tplk0jab62rgl3v_p[] = {{gm_sg7q4ebvc557r, 13}, {gm_sd99er7oafmtu, 16}};
const gm_tmpl_piece gm_tplk27ieg1b14ol_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplk51k04l6756s_p[] = {{gm_sgankvlme129s, 2}, {gm_s2urait735ofq, 4}};
const gm_tmpl_piece gm_tplkjh7li83dd9g_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smooaouqmm8dj, 1}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplkkvn546crm4n_p[] = {{gm_smooaouqmm8dj, 1}, {gm_svhavo13qha5k, 3}, {gm_s1asl1e1tvb0k, 1}, {gm_s9ff7kbg5s1vv, 9}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpll0miub09aaq7_p[] = {{gm_st3ja0nqi37bv, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpll408251sp58f_p[] = {{gm_siamquc19uikr, 1}, {gm_sk16sqfpds4ga, 17}};
const gm_tmpl_piece gm_tpll6pilv9krmhr_p[] = {{gm_st7fm661apctp, 16}, {gm_sa9dtqeprt7kf, 74}};
const gm_tmpl_piece gm_tpll8q455cp9mhi_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_sg4u1qvcufkum, 4}};
const gm_tmpl_piece gm_tplliui9i6kojq8_p[] = {{gm_s50pmptf3idds, 1}, {gm_s39mljh669qgl, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpllmofqkiu75lh_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s1faagcukkgns, 9}, {gm_s7t1ot7rgnuch, 10}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplls1lesito750_p[] = {{gm_sa9ehjurfkhlj, 16}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tplmr0a02ecbaom_p[] = {{gm_s480gcu6od53p, 60}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplmsb1klg4n6ap_p[] = {{gm_sj70rum4dd30i, 17}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplmtbqa0nc7h18_p[] = {{gm_sj815koajgkmb, 5}, {gm_sr4qbrk6tlgaa, 0}, {gm_sfdbfrv46lihd, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplmvdorhbvm2qt_p[] = {{gm_s0sgp82v8se7l, 10}, {gm_sjf6sle93kf3b, 17}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sokol7c4qt12p, 5}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpln6vfieiab6l5_p[] = {{gm_s4kq1149c9fl2, 54}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpln8ual3f7nvfq_p[] = {{gm_s3p8lcj7mb79t, 34}, {gm_s9a8dkouqsfgp, 8}};
const gm_tmpl_piece gm_tplo2tal1e749if_p[] = {{gm_s5rdhbsvrn9u0, 17}, {gm_s9mgt1mkhtf42, 5}, {gm_sl1a3p7pocs82, 14}, {gm_s959ni36b80a4, 3}};
const gm_tmpl_piece gm_tplo86vjskljqn2_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_sn8c3ncqbb12q, 7}, {gm_sv02k1ik556bb, 27}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplokoueqaolfmt_p[] = {{gm_srne5d503fcjg, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplos5garngkrde_p[] = {{gm_sn0css9oci407, 52}, {gm_sfm9elkq6bn2e, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplp3rnngb19vkd_p[] = {{gm_sup9af88eqfm1, 24}, {gm_s8c4bejqsu1da, 47}};
const gm_tmpl_piece gm_tplp5vf6lb9j092_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_slhn8pdajq30h, 64}, {gm_s4qt17ehf3kel, 15}};
const gm_tmpl_piece gm_tplp72dgv8cvduk_p[] = {{gm_sd1ldutuv1qfu, 11}, {gm_sqaji2d91cvct, 18}, {gm_s1nt8u0pgo6vn, 16}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplpog54do9oh2a_p[] = {{gm_so9fi6r28770a, 2}, {gm_s1asl1e1tvb0k, 1}, {gm_sel0tu7gvv1na, 3}};
const gm_tmpl_piece gm_tplpr87249imr2e_p[] = {{gm_su5deo5ejfk5g, 32}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplq11vafeh61qd_p[] = {{gm_som0q53jqvjh3, 4}, {gm_sta73b3lmod6c, 29}};
const gm_tmpl_piece gm_tplq2jm9n7vekeo_p[] = {{gm_sokap7vn66boo, 52}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplqbbmojia0cmf_p[] = {{gm_sn7tl9jolqoj1, 2}};
const gm_tmpl_piece gm_tplqfd6psgbs9nh_p[] = {{gm_s84q77vt7v2pf, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplqfu63ajpo70a_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplqnufra7h2p1s_p[] = {{gm_s03c24qg7i06q, 12}, {gm_s3d3pns6au9om, 60}};
const gm_tmpl_piece gm_tplr1if0cs3oolt_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sbbgtkch3q4n5, 2}};
const gm_tmpl_piece gm_tplr2tuff1mvdst_p[] = {{gm_s6g8mt9e5cjjr, 10}, {gm_s5k6emuk51u47, 26}};
const gm_tmpl_piece gm_tplrivm1rlf1ps3_p[] = {{gm_spgt2nbblhu8j, 8}, {gm_st6hj8v0h80gt, 5}, {gm_ssjhh9bdn23jf, 16}};
const gm_tmpl_piece gm_tplrp7ukmgscavj_p[] = {{gm_so9fi6r28770a, 2}, {gm_sq6v0u0m2nfv8, 22}, {gm_skqf89fdi6p8e, 11}, {gm_sn1seggk13bop, 3}};
const gm_tmpl_piece gm_tpls2fio2pf4rdq_p[] = {{gm_so9fi6r28770a, 2}, {gm_shem79vgdue54, 4}, {gm_s1asl1e1tvb0k, 1}, {gm_sb398tg9q30m5, 5}, {gm_su7f9sbon2vv7, 5}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpls3402qmr7otb_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sag4ku07t2k8t, 24}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplso4fjesdi372_p[] = {{gm_smror2m9tsk7v, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplsvom444tkjq2_p[] = {{gm_sfaklflcn39s4, 10}, {gm_sjf84a8ajg52k, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplt1i3tc7bfdhf_p[] = {{gm_sdslahffv7339, 16}, {gm_s6jlko9gsl7im, 25}, {gm_smeu8adf6pdko, 37}};
const gm_tmpl_piece gm_tplt392n8hqfhn9_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplt524tdio8698_p[] = {{gm_snl36eh5psull, 6}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplt56hco5v1mvf_p[] = {{gm_s588gob2um10i, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplu0n2ra1s30o8_p[] = {{gm_sql9r2b8fvivt, 9}, {gm_sp0ce5j43v7u2, 25}, {gm_socbkiss431o8, 17}};
const gm_tmpl_piece gm_tplu1iq79c95f9r_p[] = {{gm_sshprkvgdnvlb, 47}, {gm_sgcf5d2ehk7co, 11}};
const gm_tmpl_piece gm_tplu2kaori4llai_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s8b01h2tetj3e, 44}, {gm_sjnkguo0atpm5, 2}};
const gm_tmpl_piece gm_tplu2tisf3oaee8_p[] = {{gm_sts2e9lggtpr2, 46}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplu67atara5p0u_p[] = {{gm_sif0dkn6qfr02, 22}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplu7k4jvnnpqko_p[] = {{gm_sghbvso9tgr95, 11}, {gm_slm25hfg2udo4, 7}};
const gm_tmpl_piece gm_tplum1i7fq87rvg_p[] = {{gm_sbldpr44kjle1, 24}, {gm_spnr89edksdqp, 3}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplumuahjb5m8m8_p[] = {{gm_s6u49d04cqlg1, 16}, {gm_s33h2lce46bnm, 8}, {gm_spa4t2l419v39, 13}};
const gm_tmpl_piece gm_tplupuvr4efpn1v_p[] = {{gm_sut7mhrkhqp77, 55}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpluue9jh13g9df_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sht5iivcbi64u, 11}, {gm_st7j9rqo01n3i, 16}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplv3tv8ufguj7s_p[] = {{gm_shao7tho03fkj, 16}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplv516qd7l6o3q_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}, {gm_sjbtn8nt9amae, 2}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplvbotf15ps5s5_p[] = {{gm_scai7a7ojvpjh, 18}, {gm_st8i5uhn201op, 36}};
const gm_tmpl_piece gm_tplvps26ts7s25j_p[] = {{gm_s4ecdm0blb1vb, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_type gm_tytje7cegoml = {.size = 1, .align = 1, .name = "SysOp", .kind = GM_K_UNION, .nvariants = 58, .variants = gm_tytje7cegoml_v, .tag_offset = 0, .payload_offset = 0, .tag_size = 1, .bits = 8, .tag_signed = false};
const gm_type gm_tytje7cegoml;
const uint32_t gm_tpl00b67aeoiuop_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl051t251mssfu_i[] = {0u};
const uint32_t gm_tpl0djpliea0o38_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tpl0fdke0kkivcj_i[] = {0u, 1u};
const uint32_t gm_tpl0qht8d5me9ih_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl12e8u6hvkejb_i[] = {0u, 1u};
const uint32_t gm_tpl14b6qietv6bm_i[] = {0u, 1u};
const uint32_t gm_tpl14n6ndgi62j1_i[] = {0u, 1u};
const uint32_t gm_tpl17l9mok2be4a_i[] = {0u};
const uint32_t gm_tpl1ab83ujsuesa_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u};
const uint32_t gm_tpl1jgrbdjt2sm3_i[] = {0u};
const uint32_t gm_tpl24akea6083ka_i[] = {0u};
const uint32_t gm_tpl2d7ij9b2sa2u_i[] = {0u};
const uint32_t gm_tpl2mc2g7rvq97h_i[] = {0u};
const uint32_t gm_tpl3crcnfsq9afg_i[] = {0u, 1u};
const uint32_t gm_tpl3lqpj3d2egtb_i[] = {0u, 1u};
const uint32_t gm_tpl4agldel7o6b2_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tpl4vjhulqo9e1j_i[] = {0u};
const uint32_t gm_tpl5h4mc65ti3jt_i[] = {0u};
const uint32_t gm_tpl5hraomijgptv_i[] = {0u};
const uint32_t gm_tpl5m2t8us2v800_i[] = {0u, 1u};
const uint32_t gm_tpl5qm9nkkj1gjg_i[] = {0u, 1u};
const uint32_t gm_tpl6d7dqphpmhs7_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl6fm59pne5ng7_i[] = {0u};
const uint32_t gm_tpl6lglgm4h86cm_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl6lldue1mm65c_i[] = {0u};
const uint32_t gm_tpl6rsespo9a6nq_i[] = {0u};
const uint32_t gm_tpl70tkged35ahl_i[] = {0u, 1u};
const uint32_t gm_tpl7fidi6dd68n3_i[] = {0u};
const uint32_t gm_tpl7net9ifts13e_i[] = {0u};
const uint32_t gm_tpl7u908v0idbhi_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl83cs07slead4_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl8ocve2bpsu72_i[] = {0u};
const uint32_t gm_tpl8oih2eq1r49d_i[] = {0u, 1u};
const uint32_t gm_tpl9fn8oj7nnnsq_i[] = {0u};
const uint32_t gm_tpl9q5j6bisf2fa_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpla0a5a633lqve_i[] = {0u};
const uint32_t gm_tpla0ldfomuin4r_i[] = {0u, 1u, 2u};
const uint32_t gm_tpla40c8v3ugupi_i[] = {0u};
const uint32_t gm_tplanhmvcr622qo_i[] = {0u};
const uint32_t gm_tplb9surs05k5po_i[] = {0u, 1u};
const uint32_t gm_tplbaonrrpbr1uh_i[] = {0u};
const uint32_t gm_tplbds86ojmcoik_i[] = {0u, 1u};
const uint32_t gm_tplbfelm46ug3ld_i[] = {0u};
const uint32_t gm_tplbk1k026jl879_i[] = {0u, 1u};
const uint32_t gm_tplbo9rmalpf2vj_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplcb5rgmp3lpr2_i[] = {0u};
const uint32_t gm_tplcds7lgoqlsvc_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplcoet0p57pg4s_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplcs4vcik4uqk1_i[] = {0u, 1u};
const uint32_t gm_tpld1ficc6ikf1e_i[] = {0u};
const uint32_t gm_tpldfm52le63mtn_i[] = {0u, 1u};
const uint32_t gm_tpldj14c3jgvlnb_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpldm0f92v61rgi_i[] = {0u};
const uint32_t gm_tpldu1003b7br77_i[] = {0u, 1u, 2u};
const uint32_t gm_tple4r0jrrru5m7_i[] = {0u};
const uint32_t gm_tple68gu1adcjq9_i[] = {0u};
const uint32_t gm_tpleie0q8nvjqch_i[] = {0u};
const uint32_t gm_tplellk9btkq1f2_i[] = {0u, 1u};
const uint32_t gm_tplf2fho9tvid0p_i[] = {0u};
const uint32_t gm_tplf6hbp7abojsd_i[] = {0u, 1u};
const uint32_t gm_tplgan4klju39em_i[] = {0u};
const uint32_t gm_tplggs57b0p2or4_i[] = {0u};
const uint32_t gm_tplgp15dehsbtkk_i[] = {0u};
const uint32_t gm_tplh8soes50a6ps_i[] = {0u, 1u};
const uint32_t gm_tplhatoh83mi4is_i[] = {0u};
const uint32_t gm_tplhdb29uo8rm6j_i[] = {0u, 1u};
const uint32_t gm_tplhl4q6p2b5f92_i[] = {0u};
const uint32_t gm_tplhonv8g349dv9_i[] = {0u};
const uint32_t gm_tplhs7ofk4c8qgg_i[] = {0u};
const uint32_t gm_tpliiq04jggp7ha_i[] = {0u};
const uint32_t gm_tpliq0iop4ulk1g_i[] = {0u, 1u};
const uint32_t gm_tpliq8p2spcvq06_i[] = {0u, 1u};
const uint32_t gm_tpliufjdlri3svp_i[] = {0u, 1u};
const uint32_t gm_tplj7a4hf9tva3v_i[] = {0u};
const uint32_t gm_tplj7j0vuugbh2u_i[] = {0u, 1u};
const uint32_t gm_tplj9vh1qm5m031_i[] = {0u};
const uint32_t gm_tpljbco1er3agg5_i[] = {0u, 1u, 2u};
const uint32_t gm_tpljpjg7sv41er0_i[] = {0u};
const uint32_t gm_tpljtaapes6rh2u_i[] = {0u, 1u};
const uint32_t gm_tplk0jab62rgl3v_i[] = {0u};
const uint32_t gm_tplkte26oe5429d_i[] = {0u};
const uint32_t gm_tpll6jntfkrhtt4_i[] = {0u, 1u};
const uint32_t gm_tpll738pfnpjq8c_i[] = {0u};
const uint32_t gm_tpllaqikqjbb69k_i[] = {0u};
const uint32_t gm_tpllbgi055uoiek_i[] = {0u, 1u};
const uint32_t gm_tplld9ec28u7qtd_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpllm39516ci1mu_i[] = {0u};
const uint32_t gm_tpllmofqkiu75lh_i[] = {0u, 1u, 2u};
const uint32_t gm_tpllsre3itruefn_i[] = {0u, 1u};
const uint32_t gm_tplm6g8a9odsasi_i[] = {0u};
const uint32_t gm_tplm6qp3tlbq28j_i[] = {0u};
const uint32_t gm_tplmekan10d5buf_i[] = {0u};
const uint32_t gm_tplmk3amvcsk2gu_i[] = {0u, 1u};
const uint32_t gm_tpln3oiikkmeckc_i[] = {0u, 1u, 2u};
const uint32_t gm_tpln6vfieiab6l5_i[] = {0u};
const uint32_t gm_tplneb8585d50a4_i[] = {0u};
const uint32_t gm_tplnf26gla7mdtp_i[] = {0u};
const uint32_t gm_tplnh359qrng71h_i[] = {0u, 1u};
const uint32_t gm_tplodlbfsp8tfu3_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tploi209478dqb1_i[] = {0u};
const uint32_t gm_tplooqfb0umhrq0_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplp3rnngb19vkd_i[] = {0u};
const uint32_t gm_tplp7r8om0fn81o_i[] = {0u};
const uint32_t gm_tplpj1vfgivuj13_i[] = {0u};
const uint32_t gm_tplptgaia3s19c9_i[] = {0u};
const uint32_t gm_tplpvh6srii84sj_i[] = {0u};
const uint32_t gm_tplq0mvos8lisnf_i[] = {0u};
const uint32_t gm_tplq0stkp3a31gd_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplqbm80mnhskta_i[] = {0u, 1u, 2u};
const uint32_t gm_tplqfu63ajpo70a_i[] = {0u};
const uint32_t gm_tplqjfk6t5rn06e_i[] = {0u, 1u};
const uint32_t gm_tplqnau1elkkogs_i[] = {0u, 1u};
const uint32_t gm_tplqug1td3hpetg_i[] = {0u, 1u};
const uint32_t gm_tplr9mrmvfj4528_i[] = {0u};
const uint32_t gm_tplrlqq48dtu7p5_i[] = {0u};
const uint32_t gm_tpls4ecclriepmb_i[] = {0u, 1u};
const uint32_t gm_tplsbup40nbd6sp_i[] = {0u, 1u, 2u};
const uint32_t gm_tplt2f11tnnmi9m_i[] = {0u};
const uint32_t gm_tpltdoamgi2k9f9_i[] = {0u, 1u};
const uint32_t gm_tplu2kaori4llai_i[] = {0u, 1u};
const uint32_t gm_tplu445e39mmi7b_i[] = {0u};
const uint32_t gm_tplu4465vjgoqre_i[] = {0u};
const uint32_t gm_tplu58b6rd4mq28_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplv8ckuk7p1s8m_i[] = {0u, 1u};
const uint32_t gm_tplvonunpuh0kn8_i[] = {0u};
const uint32_t gm_tplvqfop4uu1u5q_i[] = {0u, 1u};
const uint32_t gm_tplvqtc1muq8317_i[] = {0u, 1u};
const uint8_t gm_c01fm5fgf4g[13] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,108,97,110,101,115};
const uint8_t gm_c1as3kor3pa[13] __attribute__((aligned(1))) = {103,109,95,99,115,116,114,95,97,114,114,97,121};
const uint8_t gm_c1baacolpvn[22] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,108,111,119,95,115,116,111,114,101,95,112,116,114};
const uint8_t gm_c1i8nujdgu3[48] __attribute__((aligned(1))) = {116,104,101,32,99,97,99,104,101,32,105,115,32,100,105,115,97,98,108,101,100,32,40,71,65,77,77,65,95,67,65,67,72,69,95,68,73,82,32,105,115,32,101,109,112,116,121,41};
const uint8_t gm_c1keu5gcn1a[7] __attribute__((aligned(1))) = {103,109,95,115,112,101,99};
const uint8_t gm_c1kkeq6f7mq[7] __attribute__((aligned(1))) = {105,105,105,105,105,105,58};
const uint8_t gm_c2hj25jp1q8[5] __attribute__((aligned(1))) = {100,100,100,58,100};
const uint8_t gm_c2lmta39ibd[5] __attribute__((aligned(1))) = {45,45,102,105,120};
const uint8_t gm_c4sc0lubfqj[10] __attribute__((aligned(1))) = {116,101,115,116,32,98,101,110,99,104};
const uint8_t gm_c4uoo6ehkoh[15] __attribute__((aligned(1))) = {32,33,34,35,36,37,38,39,40,41,42,43,44,45,46};
const uint8_t gm_c504sq5i0he[9] __attribute__((aligned(1))) = {103,109,95,102,111,114,109,97,116};
const uint8_t gm_c5ne1qdi7p7[11] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,114,101,99,118};
const uint8_t gm_c5tjalq562j[23] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,104,101,99,107,95,115,116,114,95,115,108,105,99,101};
const uint8_t gm_c628uli3k3p[12] __attribute__((aligned(4))) = {255,255,255,255,0,0,0,0,0,0,0,0};
const uint8_t gm_c66232j4h9h[8] __attribute__((aligned(1))) = {103,109,95,100,101,98,117,103};
const uint8_t gm_c6fvrdk2b0n[22] __attribute__((aligned(1))) = {99,108,111,115,117,114,101,32,108,97,109,98,100,97,32,99,97,112,116,117,114,101};
const uint8_t gm_c6kn01arktm[3] __attribute__((aligned(1))) = {62,64,66};
const uint8_t gm_c6o9ruov6h5[8] __attribute__((aligned(1))) = {103,109,95,102,108,117,115,104};
const uint8_t gm_c6t0rh38ll2[15] __attribute__((aligned(1))) = {95,95,115,116,97,99,107,95,112,111,105,110,116,101,114};
const uint8_t gm_c6u4h3srhov[31] __attribute__((aligned(1))) = {116,104,101,32,98,117,105,108,100,32,109,111,100,101,32,40,100,101,102,97,117,108,116,58,32,100,101,98,117,103,41};
const uint8_t gm_c6u85efse84[11] __attribute__((aligned(1))) = {115,116,97,98,108,101,95,115,111,114,116};
const uint8_t gm_c70orojok3s[11] __attribute__((aligned(1))) = {103,109,95,119,105,116,104,95,101,110,100};
const uint8_t gm_c7sdi0gm4a8[11] __attribute__((aligned(1))) = {103,109,95,114,117,110,95,109,97,105,110};
const uint8_t gm_c826abq392m[13] __attribute__((aligned(1))) = {103,109,95,99,111,118,101,114,95,112,97,116,104};
const uint8_t gm_c86g9nqugnt[13] __attribute__((aligned(1))) = {103,109,95,102,105,110,100,95,111,117,116,101,114};
const uint8_t gm_c8bsr7cgh3j[18] __attribute__((aligned(1))) = {103,109,95,114,117,110,95,109,97,105,110,95,102,105,98,101,114,115};
const uint8_t gm_c8dpqdvd50s[4] __attribute__((aligned(1))) = {105,105,105,58};
const uint8_t gm_c903qc3thu8[19] __attribute__((aligned(1))) = {103,109,95,119,97,115,105,95,102,105,98,101,114,95,101,110,116,114,121};
const uint8_t gm_c915b92mhbu[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,103,105,118,101,95,105,100,120,115};
const uint8_t gm_c9325bg5d5n[20] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,111,114,101,105,103,110,95,99,97,112,115};
const uint8_t gm_c9tbf5kn6tl[9] __attribute__((aligned(1))) = {103,109,95,110,116,95,97,114,103};
const uint8_t gm_cc2uavlfe5j[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,111,108,100,101,115,116};
const uint8_t gm_cd30bp52p78[11] __attribute__((aligned(1))) = {103,109,95,115,110,112,114,105,110,116,102};
const uint8_t gm_cda87ofb37h[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,114,101,103,95,116,108,115};
const uint8_t gm_cdg6iib59cd[2] __attribute__((aligned(1))) = {110,115};
const uint8_t gm_ce539v4ug9j[16] __attribute__((aligned(1))) = {103,109,95,97,115,97,110,95,116,111,95,102,105,98,101,114};
const uint8_t gm_cf6ql0kffhg[8] __attribute__((aligned(1))) = {99,111,110,115,116,97,110,116};
const uint8_t gm_cf77agrbbv5[15] __attribute__((aligned(1))) = {103,109,95,97,108,116,115,116,97,99,107,95,107,101,121};
const uint8_t gm_cfi8o27oni0[3] __attribute__((aligned(1))) = {110,111,116};
const uint8_t gm_cg6nbhmradv[6] __attribute__((aligned(1))) = {103,109,95,117,110,119};
const uint8_t gm_cgqf9ts1s3v[14] __attribute__((aligned(1))) = {115,116,97,98,108,101,95,115,111,114,116,95,98,121};
const uint8_t gm_cgsb4vdp8u1[38] __attribute__((aligned(1))) = {116,104,101,32,116,97,114,103,101,116,32,40,100,101,102,97,117,108,116,58,32,116,104,101,32,67,32,99,111,109,112,105,108,101,114,39,115,41};
const uint8_t gm_cheo57u0oc5[14] __attribute__((aligned(1))) = {103,109,95,122,111,110,101,95,99,97,108,108,111,99};
const uint8_t gm_chifcrrtlq6[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,118,105,101,119};
const uint8_t gm_chu76sl03kb[13] __attribute__((aligned(1))) = {104,97,115,104,95,109,97,112,95,119,105,116,104};
const uint8_t gm_ci23qn090f6[17] __attribute__((aligned(1))) = {103,109,95,108,101,120,105,99,97,108,108,121,95,115,97,109,101};
const uint8_t gm_civ2ud9c5po[10] __attribute__((aligned(1))) = {103,109,95,101,110,118,95,118,97,114};
const uint8_t gm_cj4ge4vvlni[5] __attribute__((aligned(1))) = {68,101,98,117,103};
const uint8_t gm_cj8gnuavshp[12] __attribute__((aligned(1))) = {103,109,95,99,108,95,99,97,108,108,111,99};
const uint8_t gm_cj8mioqg6ek[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,117,120,95,100,101,115,99};
const uint8_t gm_cjhlsbpuja0[6] __attribute__((aligned(1))) = {105,105,105,108,108,58};
const uint8_t gm_cjlachn9fir[13] __attribute__((aligned(1))) = {103,109,95,99,104,95,114,101,103,105,111,110,115};
const uint8_t gm_cjq42j6t7qk[14] __attribute__((aligned(1))) = {103,109,95,102,105,110,105,115,104,95,109,97,105,110};
const uint8_t gm_cjqd5jmi3j0[8] __attribute__((aligned(1))) = {103,109,95,108,100,95,118,95};
const uint8_t gm_cjsfg39fmbq[12] __attribute__((aligned(1))) = {103,109,95,102,115,95,114,101,109,111,118,101};
const uint8_t gm_cjt3l7htolp[13] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,108,97,110,101,115};
const uint8_t gm_ck9pjahg9ap[3] __attribute__((aligned(1))) = {102,54,52};
const uint8_t gm_ckglcrlca0g[13] __attribute__((aligned(1))) = {103,109,95,102,109,116,95,102,105,101,108,100,115};
const uint8_t gm_ckq6e7hrc93[13] __attribute__((aligned(1))) = {115,116,114,117,99,116,32,114,101,99,111,114,100};
const uint8_t gm_ckvlel96bm5[35] __attribute__((aligned(1))) = {99,104,101,99,107,32,98,117,105,108,100,32,114,117,110,32,116,101,115,116,32,98,101,110,99,104,32,108,105,110,116,32,102,105,120};
const uint8_t gm_cl3emhjna2g[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,102,114,111,109,95,99};
const uint8_t gm_clchl8utkfc[13] __attribute__((aligned(1))) = {45,45,115,104,111,119,45,111,117,116,112,117,116};
const uint8_t gm_clq0dokb71c[10] __attribute__((aligned(1))) = {103,109,95,99,104,95,102,114,101,101};
const uint8_t gm_cml0aj2hi94[12] __attribute__((aligned(1))) = {103,109,95,99,104,95,114,101,103,105,111,110};
const uint8_t gm_cmm97l4mbhh[13] __attribute__((aligned(1))) = {103,109,95,112,105,112,101,95,114,101,97,100,121};
const uint8_t gm_cn2c0dgg5e8[4] __attribute__((aligned(1))) = {98,111,111,108};
const uint8_t gm_cna5t6g5c6f[7] __attribute__((aligned(1))) = {71,73,84,95,68,73,82};
const uint8_t gm_cnh5e2meqcl[133] __attribute__((aligned(1))) = {96,45,45,98,97,99,107,101,110,100,61,99,114,97,110,101,108,105,102,116,96,32,105,115,32,110,111,116,32,115,117,112,112,111,114,116,101,100,58,32,103,97,109,109,97,32,104,97,115,32,116,104,101,32,67,32,98,97,99,107,32,101,110,100,44,32,116,104,101,32,110,97,116,105,118,101,32,111,110,101,32,97,110,100,44,32,102,111,114,32,96,114,117,110,96,44,32,96,116,101,115,116,96,44,32,97,110,100,32,96,98,101,110,99,104,96,44,32,116,104,101,32,105,110,116,101,114,112,114,101,116,101,114};
const uint8_t gm_cnvn9e61625[15] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,95,98,108,111,99,107};
const uint8_t gm_co0amvig9ac[7] __attribute__((aligned(1))) = {45,45,100,105,114,61,46};
const uint8_t gm_co7hpqta7c0[9] __attribute__((aligned(1))) = {103,109,95,99,104,95,101,110,100};
const uint8_t gm_con1v5sm0pd[12] __attribute__((aligned(1))) = {103,109,95,110,116,95,117,110,119,114,97,112};
const uint8_t gm_cos1udeokrj[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,108,111,119,95,115,116,111,114,101};
const uint8_t gm_cotkpas14ei[6] __attribute__((aligned(1))) = {115,104,97,50,53,54};
const uint8_t gm_covf22d3oui[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,104,101,97,112,95,97,108,108,111,99};
const uint8_t gm_cpbj0me6jah[4] __attribute__((aligned(1))) = {108,108,58,108};
const uint8_t gm_cpmmcnjkqj3[4] __attribute__((aligned(1))) = {119,114,97,112};
const uint8_t gm_cq00jt7a9b6[7] __attribute__((aligned(1))) = {103,109,95,99,111,110,116};
const uint8_t gm_cql4mjtqcjn[13] __attribute__((aligned(1))) = {103,109,95,116,114,97,112,95,98,121,116,101,115};
const uint8_t gm_cqma2eq6ij1[80] __attribute__((aligned(1))) = {117,115,97,103,101,58,32,103,97,109,109,97,32,102,109,116,32,91,45,45,99,104,101,99,107,93,32,60,102,105,108,101,32,111,114,32,100,105,114,101,99,116,111,114,121,62,46,46,46,32,40,96,45,96,32,102,105,108,116,101,114,115,32,115,116,100,105,110,32,116,111,32,115,116,100,111,117,116,41,10};
const uint8_t gm_cqr9rvarpt8[11] __attribute__((aligned(1))) = {103,109,95,117,49,50,56,95,100,101,99};
const uint8_t gm_cqtn1r3tf68[2] __attribute__((aligned(1))) = {73,110};
const uint8_t gm_cr7rlusdtcd[13] __attribute__((aligned(1))) = {103,109,95,102,117,116,101,120,95,119,97,105,116};
const uint8_t gm_cre7u6dhl25[15] __attribute__((aligned(1))) = {45,102,105,102,45,99,111,110,118,101,114,115,105,111,110};
const uint8_t gm_crqtf8q1q5l[13] __attribute__((aligned(1))) = {98,105,110,97,114,121,95,115,101,97,114,99,104};
const uint8_t gm_csti71l2ck1[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,117,120,95,119,111,114,100,115};
const uint8_t gm_ct8r01i0mu4[13] __attribute__((aligned(1))) = {103,109,95,110,116,95,99,104,101,99,107,95,119};
const uint8_t gm_cujjhoktdvt[41] __attribute__((aligned(1))) = {110,111,32,98,97,110,110,101,114,32,97,110,100,32,112,114,111,109,112,116,115,44,32,101,118,101,110,32,111,110,32,97,32,116,101,114,109,105,110,97,108};
const uint8_t gm_cunll0efv2j[11] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,115,101,110,100};
const uint8_t gm_cutqqbo7hh7[5] __attribute__((aligned(1))) = {116,114,117,110,99};
const uint8_t gm_cv1k0tlnra9[4] __attribute__((aligned(1))) = {105,105,105,58};
const uint8_t gm_s0116oq3lk1rs[4] = "`\012\012";
const uint8_t gm_s01f4b8qs4qp5[16] = "gm_safe_waiting";
const uint8_t gm_s01kcog235p88[45] = "another function is already exported as `{}`";
const uint8_t gm_s03c24qg7i06q[13] = "dependency `";
const uint8_t gm_s04a35h53le03[43] = "this call is not an iterator (it returns `";
const uint8_t gm_s06nnq6fe98bg[53] = "`{}` scales `{}` by its element type `{}`, not by {}";
const uint8_t gm_s089if5c0b668[6] = "ULL);";
const uint8_t gm_s0963m82avtn1[23] = "%{} is not a temporary";
const uint8_t gm_s0ajhhgcemkg1[18] = "` has no column `";
const uint8_t gm_s0b4nsmmmqukr[12] = "float lanes";
const uint8_t gm_s0irgfjsc3pat[76] = "unexpected whitespace character U+{:04X}; only space and tab are whitespace";
const uint8_t gm_s0jbakoflqfkm[2] = "k";
const uint8_t gm_s0rhh4q7cpm4k[20] = ".next); continue; }";
const uint8_t gm_s0tcmdi0f1hme[46] = " = gm_safe_stack_top; gm_safe_frame_cap gm_bf";
const uint8_t gm_s15gg5sblr4kl[4] = " s\012";
const uint8_t gm_s170memutnvs0[19] = "make_prerequisites";
const uint8_t gm_s174sqhpcliev[43] = "expected an integer array length, found a ";
const uint8_t gm_s19ndlkgdtviu[6] = "named";
const uint8_t gm_s1b5tn3crejqs[11] = "; memset(&";
const uint8_t gm_s1b80v2hb8d4l[72] = "if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == ";
const uint8_t gm_s1c4sfff8ac39[7] = "is not";
const uint8_t gm_s1emqv9srjhhk[38] = " is not converted to it; spread it: `";
const uint8_t gm_s1fsfd0lcgf8e[17] = "dangling-address";
const uint8_t gm_s1g2ac815dje3[15] = "switch ({}) {{";
const uint8_t gm_s1h7h9updp99l[54] = "an index must have an unsigned integer type, not `{}`";
const uint8_t gm_s1i8hjt8pk6kt[39] = "((gm_closure){{{}, (void *)&F.h, {}}})";
const uint8_t gm_s1mgkad218qag[19] = "unsupported URI {}";
const uint8_t gm_s1pfh89airaa0[13] = "thread_spawn";
const uint8_t gm_s1pmmpf8t54g4[23] = "`{}` takes no receiver";
const uint8_t gm_s1s3m1fet79ge[7] = "gm_hcx";
const uint8_t gm_s1u0odc4938o8[58] = "` is not a label of an enclosing `while`, `for` or `with`";
const uint8_t gm_s1uq73uineubo[35] = "GM_ST({}, (uint8_t *)&{}, ({}){});";
const uint8_t gm_s21oa7eufb59l[58] = "`{}.{}` is reserved for the builtin of that name (\302\2477.10)";
const uint8_t gm_s244ts3klchej[25] = "to begin the effect body";
const uint8_t gm_s24chpb914bep[6] = "IsInf";
const uint8_t gm_s24s9g8r9gc0v[7] = "` to `";
const uint8_t gm_s26ul1d5snk55[9] = "env_exit";
const uint8_t gm_s27tmg3h56aru[53] = "missing argument for the compile-time parameter `{}`";
const uint8_t gm_s2c2r23li2if2[8] = "to free";
const uint8_t gm_s2cgbvfh1b7rp[6] = "clang";
const uint8_t gm_s2esb38j7hkqv[31] = "to pass its result, call it: `";
const uint8_t gm_s2g22j1o1t23e[4] = ")) ";
const uint8_t gm_s2gtin895e08a[18] = "GM_FAST_MATH_BODY";
const uint8_t gm_s2lcii16lv48g[9] = "{} or {}";
const uint8_t gm_s2lldqflqcpmt[3] = "_v";
const uint8_t gm_s2qcdb7brsccv[123] = "this points into a field of a `#packed` struct, where a `{}` may be misaligned; copy the field to a local first (\302\2475.10.4)";
const uint8_t gm_s2uam2aooc619[4] = "[1]";
const uint8_t gm_s2uca39k7srr5[13] = "gm_dt{}{}_{}";
const uint8_t gm_s2uphqpvb2vhh[4] = "Div";
const uint8_t gm_s32oh2ue3o8m5[8] = ".ptr, *";
const uint8_t gm_s378kfmdl5enf[17] = "1 value is given";
const uint8_t gm_s38rtd27u976k[15] = "stack overflow";
const uint8_t gm_s398novfl4jrd[5] = "sqrt";
const uint8_t gm_s3dflsv7jdvmc[44] = "internal error: a jump out of deferred code";
const uint8_t gm_s3e818t2qbjbh[5] = "addr";
const uint8_t gm_s3erfe82rop7u[5] = "<{}>";
const uint8_t gm_s3fj8brek97co[86] = "a constant pattern needs an integer, `bool` or string, not `{}`; compare with a guard";
const uint8_t gm_s3la5l2o2cgbq[43] = " (\302\2477.4.7): write the other operand as one";
const uint8_t gm_s3lik4tvvjana[65] = "`#bits` takes the underlying unsigned integer type: `#bits(u16)`";
const uint8_t gm_s3o2km4i906va[32] = "constant `{}` depends on itself";
const uint8_t gm_s3ol5q9br79vf[8] = "FsLstat";
const uint8_t gm_s3p17h7dbk8us[8] = "_string";
const uint8_t gm_s3t7gv740qicd[10] = "intrinsic";
const uint8_t gm_s3thrieq7sddl[23] = "` is not available on ";
const uint8_t gm_s403c4opvpe1m[86] = "this compile-time value cannot be computed from compile-time parameters here (\302\24716.5)";
const uint8_t gm_s40jlud5pi248[16] = "{} placeholders";
const uint8_t gm_s41bap0m04tt9[12] = " (expected ";
const uint8_t gm_s49hc37hqf8v6[13] = "atomic_store";
const uint8_t gm_s4efr72f9s8j4[29] = "] != 0; h = gm_mix64(h, s);\012";
const uint8_t gm_s4ehc7fsh7k20[42] = "after the effect of a handler declaration";
const uint8_t gm_s4ehfliahvei9[6] = "{}/{}";
const uint8_t gm_s4h2qpm1qm9a0[8] = "binary ";
const uint8_t gm_s4hd92lokmtot[4] = ">> ";
const uint8_t gm_s4hpf7ii3vj1c[4] = "-MF";
const uint8_t gm_s4jmvuc273b30[12] = "block_typed";
const uint8_t gm_s4k36hl9k22np[63] = "the archive contains the path `{}`, which leaves its directory";
const uint8_t gm_s4kk89a9g8p84[146] = "gm_sptr tp{} = {}; uintptr_t tl{} = {}; if (tl{} != 0) (void)gm_safe_check_r(tp{}, tl{}, {}); gm_trap_bytes((const uint8_t *)tp{}.ptr, tl{}, {});";
const uint8_t gm_s4kq1149c9fl2[55] = "a math vector's elements are integers or floats, not `";
const uint8_t gm_s4lahodm6u7jp[346] = "vectors have no method `.{}`; they have `reduce_sum`, `reduce_min`, `reduce_max`, `min`, `max`, `abs`, `sqrt`, `to`, `trunc`, `wrap`, `round`, `floor`, `ceil`, `sat`, `shuffle`, `swizzle`, `store` and the comparisons `lanes_eq`, `lanes_ne`, `lanes_lt`, `lanes_le`, `lanes_gt` and `lanes_ge`, and masks `all`, `any`, `count` and `select` (\302\24721.3)";
const uint8_t gm_s4p53khe03les[18] = "{} {} = {} >> {};";
const uint8_t gm_s4q8cddc9473e[14] = "(void *)&{}, ";
const uint8_t gm_s512m3mlvu0cv[106] = "(\342\200\246)` with only the types and `::` values, or give a function pointer type that determines them (\302\24716.7)";
const uint8_t gm_s516pv14t5t6i[73] = "`#soa` cannot store `{}`: the fields of a `#bits` struct have no address";
const uint8_t gm_s51lfi73niqcd[62] = "    if (!gm_unw.kind) gm_trap(\"a fiber's function returned\", ";
const uint8_t gm_s521on3hdq96i[4] = "!{}";
const uint8_t gm_s54i43u46bmip[3] = "\302\247";
const uint8_t gm_s55bilge3vko0[13] = "; i++) if (!";
const uint8_t gm_s55g9qp4arkn7[8] = "gm_rt.h";
const uint8_t gm_s585om8jb9mop[25] = " exists and is not empty";
const uint8_t gm_s5911prgv28o1[7] = "&gm_gr";
const uint8_t gm_s5fdm0n0s8bq4[30] = "unknown calling convention `.";
const uint8_t gm_s5rmuhkvc1mre[16] = "gm_safe_quiesce";
const uint8_t gm_s5u2kh0r9cm9p[7] = "gm_unw";
const uint8_t gm_s5vn66tnlipdf[19] = "gm_run_main_fibers";
const uint8_t gm_s619rbci7p06v[20] = "({})({} >> (int){})";
const uint8_t gm_s65khs4s753q2[11] = "net_listen";
const uint8_t gm_s6crgcpmbnbjd[11] = ")` (\302\2475.2)";
const uint8_t gm_s6k5k2kcfu4ll[10] = "coverage-";
const uint8_t gm_s6l4819n1e7ou[9] = ", true, ";
const uint8_t gm_s6mq991cbd8md[53] = "__typeof__({}) {} = {}; memcpy(&{}, &{}, sizeof {});";
const uint8_t gm_s6pnfrub0rj1t[6] = "fetch";
const uint8_t gm_s6srmcrvka8iq[32] = " = gm_env_var((const uint8_t *)";
const uint8_t gm_s6uis6ovn881c[9] = " modules";
const uint8_t gm_s6vmoui2ivq06[10] = "(int64_t)";
const uint8_t gm_s6vstugpp3ivo[58] = "`; its columns, `a.f`, are arrays and slices with methods";
const uint8_t gm_s71u85v3jrj86[63] = "this name has no declaration in the source that can be renamed";
const uint8_t gm_s72phirci8af3[25] = "__builtin_convertvector(";
const uint8_t gm_s72spi38glhvs[10] = "unwrap_of";
const uint8_t gm_s74m4oebok8ai[11] = "{}{}, {}{}";
const uint8_t gm_s759q7smc97t0[75] = "`else e =>` needs a condition that is a single binding on a result (\302\2478.2)";
const uint8_t gm_s7628qergfok6[11] = ".gitignore";
const uint8_t gm_s79m5echv69dr[14] = "static const ";
const uint8_t gm_s7afre9utfb7n[8] = "->fn = ";
const uint8_t gm_s7f20jcvi8b21[16] = "gm_nt_mix_bytes";
const uint8_t gm_s7f8bb20dn4gg[21] = "cannot use the path ";
const uint8_t gm_s7g83ihd4jcg1[35] = "    gm_safe_init_aux_table(gm_ad, ";
const uint8_t gm_s7kg16l1bme6s[11] = "this array";
const uint8_t gm_s7lhmo4917v63[31] = "#define GM_FREESTANDING 1\012{}{}";
const uint8_t gm_s7mhpbh399e5s[4] = "^fn";
const uint8_t gm_s7mmjn8cgbhv8[67] = "` modifies its receiver, which must be a variable, not a temporary";
const uint8_t gm_s7o8jjfu3gn58[15] = ", s); memcpy(&";
const uint8_t gm_s7pgps43h1eg7[41] = "internal error: `resume` without a frame";
const uint8_t gm_s7rk1k9jrjscv[81] = "expected `{` after the condition, found `=`; to compare values, use `is` (\302\2477.6)";
const uint8_t gm_s7rltjaeh634d[11] = "AllocCheck";
const uint8_t gm_s7suf3349hm4t[13] = "((uint64_t)(";
const uint8_t gm_s7u0p3hthk80r[9] = "abs_diff";
const uint8_t gm_s81dvppjuktle[9] = "gm_v{}{}";
const uint8_t gm_s84bra4h6kp3s[57] = "(intptr_t)((uintptr_t){} - (uintptr_t){}) / (intptr_t){}";
const uint8_t gm_s84q77vt7v2pf[6] = "gm_fa";
const uint8_t gm_s8av0350tfnk3[20] = "#pragma pop_macro(\"";
const uint8_t gm_s8ctm0r9etgnl[48] = "`p!` matches a successful result, but this is `";
const uint8_t gm_s8kfjp2od2jrl[51] = "attribute `#{}` does not apply to a foreign member";
const uint8_t gm_s8kr43nig4sns[8] = " *gm_Fp";
const uint8_t gm_s8m5q4i8uoe5j[6] = "match";
const uint8_t gm_s8m8lg034q48k[23] = "compiler/parse/lits.gm";
const uint8_t gm_s8qpjmalo4drt[13] = " argument(s)";
const uint8_t gm_s8r46csif2nbi[4] = "[0]";
const uint8_t gm_s8ro53eq54s60[44] = "`#thread_local` applies only to a `#global`";
const uint8_t gm_s8rv63m5o5imh[9] = "{}\000{}\000{}";
const uint8_t gm_s8smqaa2ks5mb[9] = ".ptr, nn";
const uint8_t gm_s8vr59fbqtsbn[10] = "max_value";
const uint8_t gm_s90knrndp135m[6] = "=> {}";
const uint8_t gm_s93ft79mfnlvp[10] = " failed, ";
const uint8_t gm_s94a48vj74t8b[74] = "the exponent is larger than {}, the limit of this implementation (\302\24723.5)";
const uint8_t gm_s965n8o245s16[10] = "--target=";
const uint8_t gm_s9ahj85e3uamt[12] = "pow_checked";
const uint8_t gm_s9bggu8oepdvs[19] = ": warning: public ";
const uint8_t gm_s9dq8mbgn8du3[35] = "const uint8_t *ev{}; size_t evn{};";
const uint8_t gm_s9eqc3kak4tak[23] = "the C compiler `{}` {}";
const uint8_t gm_s9ghiqsbifs82[49] = "this value is returned, but a deferred call of `";
const uint8_t gm_s9hi985r6f61m[3] = ">>";
const uint8_t gm_s9mmepka9n2j2[10] = "`, found ";
const uint8_t gm_s9r71kmnlqpv8[17] = "` needs exactly ";
const uint8_t gm_s9sfk4cm0i8u4[8] = "aborted";
const uint8_t gm_sa05vipu6bbea[22] = "memset({}, 0xAA, {});";
const uint8_t gm_sa291memmphhk[15] = "SourceLocation";
const uint8_t gm_sa2qid34u7vod[39] = ", which no allocator provided (\302\24715.6)";
const uint8_t gm_sa4ut4r0m2dkk[7] = ".tdata";
const uint8_t gm_sa5jkah09l2ke[20] = "write it by name: `";
const uint8_t gm_sa5kad76tohle[3] = "])";
const uint8_t gm_sa7refaf4ue56[45] = "dependency `{}` already exists in gamma.toml";
const uint8_t gm_saamkuuf6jrtf[8] = "fs_read";
const uint8_t gm_saco8uvrm6fd3[4] = " a[";
const uint8_t gm_saf3o40admn10[25] = "after the operation name";
const uint8_t gm_sal52ei1j638k[17] = "((uint8_t *)a{})";
const uint8_t gm_saqb7i299utsd[18] = "an effect literal";
const uint8_t gm_sars0lfrdmiq5[26] = "bad Content-Length header";
const uint8_t gm_sb2g05uae0a5c[73] = " + (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ \077 (size_t)__builtin_ctzll(";
const uint8_t gm_sb4luagqqd8ft[68] = "expected a declaration, found a pattern that is not a list of names";
const uint8_t gm_sb658vbovt6jg[37] = "gm_trap(\"reached `@unreachable()`\", ";
const uint8_t gm_sbdlpmcdardns[7] = "</tr>\012";
const uint8_t gm_sbev23l7fen9q[26] = "gm_safe_local_end(&F.fc_l";
const uint8_t gm_sbg7brok07hu6[26] = "compiler/native/inline.gm";
const uint8_t gm_sbg8fmrcjudlj[22] = "write `@{}_value({})`";
const uint8_t gm_sbh8c2m99qc83[29] = "native: a vector is expected";
const uint8_t gm_sbicj451tu4qm[4] = "\012{}";
const uint8_t gm_sbjdqrlfpuoqj[4] = "c++";
const uint8_t gm_sbjiv038rtlcj[4] = "<<=";
const uint8_t gm_sbpf3hgo18oq5[52] = "`, which the function does not declare (add `needs ";
const uint8_t gm_sbqbp3u228b97[30] = "` needs a pointer `^T`, not `";
const uint8_t gm_sbr6raqk787l2[10] = "enumerate";
const uint8_t gm_sbse0oko82bp9[42] = "`#align` takes one argument: `#align(16)`";
const uint8_t gm_sbsurq5b3g8na[22] = "`, but the value is `";
const uint8_t gm_sbtnbgj3h592u[19] = "` is handled twice";
const uint8_t gm_sbvmilijbiuka[26] = "the foreign variable `{}`";
const uint8_t gm_sbvo1o52epaqq[4] = "LF:";
const uint8_t gm_sc003f3fvnij4[17] = "integer constant";
const uint8_t gm_sc03pp1oj3q4k[7] = "FsRead";
const uint8_t gm_sc1kj351fhr7a[28] = " (build with `--backend=c`)";
const uint8_t gm_sc2dqfde3kb47[10] = "- `{}`: \012";
const uint8_t gm_sc2vklhcn26s8[20] = "gm_sview_at({}, {})";
const uint8_t gm_sc37tjaf38s71[9] = "--format";
const uint8_t gm_sc5p6b8d5c87a[13] = "GAMMA_RUNNER";
const uint8_t gm_sc6rpd4ht7619[4] = ").p";
const uint8_t gm_scca34uh5mv1c[16] = "target_features";
const uint8_t gm_scdriceva0ei2[11] = " (handler)";
const uint8_t gm_scdvfuibnc2bu[11] = "gm_sptr fp";
const uint8_t gm_scl23lh8vt0j3[15] = "type function ";
const uint8_t gm_scl69k9ct9m19[16] = "tag_offset = {}";
const uint8_t gm_scldd26k6fur2[38] = "does not target the architecture of `";
const uint8_t gm_scqrlin5l437v[9] = "lanes_ge";
const uint8_t gm_scr60nbumsj2h[25] = "`: import it and write `";
const uint8_t gm_scvb80fgq305s[11] = ", inputs: ";
const uint8_t gm_sd1p8cbphfkq4[156] = "fibers (`with \342\200\246 on`) need a context switch, which the runtime has only for x86-64, AArch64, s390x, Arm and RISC-V; this freestanding target ({}) has none";
const uint8_t gm_sd1smnnii4cig[7] = "sha256";
const uint8_t gm_sd25v201ev3d4[30] = "unexpected character U+{:04X}";
const uint8_t gm_sd3a17sd7gp5u[9] = "perform ";
const uint8_t gm_sd4ofobg476gr[13] = "gm_sview_at(";
const uint8_t gm_sd77rk00a5btd[9] = "); bool ";
const uint8_t gm_sde2pekt9oc5v[4] = "+|=";
const uint8_t gm_sdi58fds59v3t[30] = " satisfies the requirements: ";
const uint8_t gm_sdjp1iiokf034[25] = "compiler/check/spread.gm";
const uint8_t gm_sdk5dlg8jcakk[49] = "    GM_ST(uintptr_t, m.b + {}, (uintptr_t)len);\012";
const uint8_t gm_sdko2shp3619i[4] = "are";
const uint8_t gm_sdq31tldc1ff5[20] = "payload_offset = {}";
const uint8_t gm_sdtg1f90mb3ek[44] = "    return GM_LD({}, {}) == GM_LD({}, {});\012";
const uint8_t gm_sduaucpbcr6v5[69] = "`try` needs the function to return an optional or a result, not `{}`";
const uint8_t gm_sdvlm6i5s2j37[23] = "    GM_FAST_MATH_BODY\012";
const uint8_t gm_se01ng9cs6jft[7] = "lir_of";
const uint8_t gm_se1o86tfofp2j[72] = "`{}` after a `bool` takes only another `bool`, but this is `{}` (\302\2477.8)";
const uint8_t gm_se24c7hpp401n[11] = "gamma.toml";
const uint8_t gm_se61bv3cn2p2r[18] = " type argument(s)";
const uint8_t gm_se62v1mjbig2r[21] = "the operands of `{}`";
const uint8_t gm_sea8ufbteru3g[16] = "generate_native";
const uint8_t gm_secrjke11f3ph[13] = "GM_NOINLINE ";
const uint8_t gm_sed3pofb5bu9b[26] = "the {} `{}` is never used";
const uint8_t gm_sedq394prkqe4[10] = "`a[i].{}`";
const uint8_t gm_sefndhhn10fqn[15] = "block_expected";
const uint8_t gm_seg4idqqmijmd[34] = "`clamp` of floats at compile time";
const uint8_t gm_sehf1ajl5jbrm[6] = ", 1, ";
const uint8_t gm_sejjhjco6f61p[8] = ".ptr = ";
const uint8_t gm_sekndapa5m95n[12] = "- `{}`: {}\012";
const uint8_t gm_sellfthspl9li[9] = "%{} = {}";
const uint8_t gm_sep8ve6ec8tv7[24] = "` by value to or from C";
const uint8_t gm_sf0vapu8k8gna[42] = "gm_node gm_inst = *inst; inst = &gm_inst;";
const uint8_t gm_sf24jo61ba8vn[23] = "a `#soa []const` slice";
const uint8_t gm_sf5brl3u7mr5h[7] = "store ";
const uint8_t gm_sf6i3pjks8s6u[21] = " is not a plain name";
const uint8_t gm_sf70uj74f828j[30] = "(size_t)__builtin_popcountll(";
const uint8_t gm_sfch9mo7lqp8l[3] = "Or";
const uint8_t gm_sfif278eeflhm[4] = "[^]";
const uint8_t gm_sfk6f4aqk56nc[10] = ".shstrtab";
const uint8_t gm_sfkltptf1cpph[48] = "(void)gm_safe_stack_push(&F.fc_l{}, F.l{}, {});";
const uint8_t gm_sfm0hseeqersg[25] = "    h = gm_mix64(h, n);\012";
const uint8_t gm_sfmn0k0bati0o[87] = "`{}.{}` does not take a `{}` first, so it is called by its name: `{}.{}(\342\200\246)` (\302\2477.10)";
const uint8_t gm_sfnph9ql8pqb1[21] = "converting from `{}`";
const uint8_t gm_sfpnp190uvmtl[59] = ");\012    if (!pn) gm_trap(\"no handler installed for effect `";
const uint8_t gm_sfq1ftd0939vg[7] = "F.fc_l";
const uint8_t gm_sfq6b6v45hv1v[64] = "<!doctype html>\012<html lang=\"en\">\012<head>\012<meta charset=\"utf-8\">\012";
const uint8_t gm_sfsrjkeonr0ad[51] = " is not written by any placeholder of the template";
const uint8_t gm_sfv26hkjngt1i[6] = "Plain";
const uint8_t gm_sg12s7bns50dg[201] = "this array length is not supported in a type: a length computed from compile-time parameters may use only `usize` parameters, integer constants and the plain operators `+ - * / % << >> & | ~` (\302\24716.5)";
const uint8_t gm_sg3acic2chh26[34] = "for (uint32_t k{} = 0;; k{}++) {{";
const uint8_t gm_sg6iftc6c3tph[47] = "stack overflow: `{}` needs a frame of {} bytes";
const uint8_t gm_sg7ehu0788odv[8] = " != 0);";
const uint8_t gm_sg82mujgottmf[25] = "compiler/check/assign.gm";
const uint8_t gm_sg972g96hnmsm[59] = "a `using` field must have a struct or slice type, not `{}`";
const uint8_t gm_sg9f7nkpuurvt[74] = "` applies only to `#bits` structs whose fields are all `bool` or integers";
const uint8_t gm_sgeq7puuekvle[53] = "a dotted key cannot extend a table defined elsewhere";
const uint8_t gm_sgg8498ffjde3[10] = "gm_cap_{}";
const uint8_t gm_sgh4cf979ohjn[11] = "atomic_cas";
const uint8_t gm_sgie3las787c9[31] = "(\342\200\246)` takes exactly one value";
const uint8_t gm_sglgjrjci6t1d[25] = "`{}` has no variant `{}`";
const uint8_t gm_sgspc9im84cfh[25] = "    memcpy({}, {}, {});\012";
const uint8_t gm_sgur19lpnttci[7] = " != 0)";
const uint8_t gm_sgvnpogt67see[6] = "cross";
const uint8_t gm_sh337b2qsuvaf[5] = "i586";
const uint8_t gm_sh4b8t54h2jna[49] = "`for` iterates over ranges of integers, not of `";
const uint8_t gm_sh5qb2l9hubh3[9] = " (\302\2476.6)";
const uint8_t gm_sh7dbt4gdrljc[19] = "cannot read {}: {}";
const uint8_t gm_sheokv0g7eanf[50] = "internal error: a test of a place of unknown type";
const uint8_t gm_shepuag6qq1sl[21] = "unknown intrinsic `@";
const uint8_t gm_shf2qm6r09lat[7] = " (run)";
const uint8_t gm_shgs4mhfo83d2[9] = "self, {}";
const uint8_t gm_shhlfsve4gvoq[72] = "`{}` cannot be inlined at every call site: it can call itself (\302\24711.10)";
const uint8_t gm_shlds5pd69pfn[16] = " is not a label";
const uint8_t gm_shmmkvp83pr05[18] = "    return true;\012";
const uint8_t gm_shn4b04riimu9[14] = "a math vector";
const uint8_t gm_shp2btrg6e14g[29] = "` has no `//!` documentation";
const uint8_t gm_shquosh21q7fg[14] = "gm_nt_f16_set";
const uint8_t gm_shv4avtqvfr4p[6] = "needs";
const uint8_t gm_si2ks4lbjbojr[22] = " ((uint8_t *)&errno)\012";
const uint8_t gm_si416c0mdacrd[5] = " = &";
const uint8_t gm_sic6qqim15h1p[15] = "on_host_thread";
const uint8_t gm_sil0do0eri7f7[44] = "C string literals may not contain NUL bytes";
const uint8_t gm_silop0tio8u7e[105] = "GM_ST({}, (uint8_t *)&{}, ({})(((unsigned __int128)GM_LD({}, {}) & ~({} << {})) | ((({}) & {}) << {})));";
const uint8_t gm_sio6bogdhis0p[2] = "\\";
const uint8_t gm_siqaapb0mqsrg[14] = "proc_close_in";
const uint8_t gm_sirn403kqiulo[29] = "`@bswap` of a part of a byte";
const uint8_t gm_sis7td48ftki1[651] = "GM_NOINLINE {} {{\012    gm_buf b = {{0}};\012    uint8_t sb[GM_VIEW_SCRATCH];\012    const void *fd;\012    uint64_t dc;\012    size_t fn = gm_format_view(&b, sb, d, v, &fd, &dc);\012    if (fn != 0) {{\012        gm_safe_frame_cap *mark = gm_safe_stack_top; gm_safe_frame_cap fc;\012        uint64_t ch = dc != 0 \077 dc : gm_safe_stack_push(&fc, (void *)fd, fn);\012        {} a; memset(&a, 0, sizeof a);\012        gm_safe_val_store_ptr(a.b, a.c, {}, 0, (gm_sptr){{(uintptr_t)fd, ch}});\012        GM_ST(uintptr_t, a.b + {}, (uintptr_t)fn);\012        {}(cx, a, file, line, col);\012        gm_safe_stack_pop(mark);\012    }}\012    if (b.data) gm_buf_free(&b);\012    return gm_unw.kind != 0;\012}}\012";
const uint8_t gm_sismcavhg9rl5[24] = "compiler/native/flow.gm";
const uint8_t gm_sitfp4vhvj1ba[72] = "`v.shuffle(w, \342\200\246)` takes a `w` of the same type as `v`, `{}`; not `{}`";
const uint8_t gm_situapcg7atp6[3] = " @";
const uint8_t gm_sj3b1lpko84b7[21] = "{}/{}/{}/{}/{}/{}/{}";
const uint8_t gm_sj6ih18t5qqaf[36] = "static __attribute__((aligned(4))) ";
const uint8_t gm_sj7sbm8e8u97n[5] = "lib-";
const uint8_t gm_sjcm18p35o9rq[4] = ", &";
const uint8_t gm_sjdp8sdklbijb[26] = "compiler/native/switch.gm";
const uint8_t gm_sjeopa747clpb[4] = " {}";
const uint8_t gm_sjeqed5d3f5pb[26] = "this `try` always returns";
const uint8_t gm_sjf6sle93kf3b[18] = " = gm_fiber_new(&";
const uint8_t gm_sjfdnh735o7f8[5] = " = (";
const uint8_t gm_sjgjjqhek1h0r[17] = "gm_safe_ptr_add(";
const uint8_t gm_sjh6cl9hs66k6[37] = "(void);\012static inline uint8_t *gm_ga";
const uint8_t gm_sjhi85r5ki9g5[23] = "check range {}..{}{}{}";
const uint8_t gm_sjsokj7ll1qcv[76] = "types cannot be stored in variables; use `::` at top level for a type alias";
const uint8_t gm_sk0g3po7mv29v[12] = "file_sha256";
const uint8_t gm_sk0kqh2pa96ut[73] = "`#soa` cannot store `{}`: its field `len` would hide the length, `a.len`";
const uint8_t gm_sk0r84vdcvmnk[13] = "); if (f) { ";
const uint8_t gm_sk175hsmu7b99[22] = "    switch (which) {\012";
const uint8_t gm_sk2oomiuvp44g[6] = ") \077 (";
const uint8_t gm_sk2sae8qmnmbb[31] = "`::`, `:=` or `:` in a binding";
const uint8_t gm_sk30h53vgth78[23] = "((gm_closure){(void *)";
const uint8_t gm_sk58ngu8da4p7[101] = "static bool {}(gm_sptr code, void *env, gm_node *cx, const gm_type *t, gm_sview v, const gm_spec *s)";
const uint8_t gm_sk6889kd59up6[60] = "` cannot precede an array type; only `#simd` and `#vec` can";
const uint8_t gm_sk89mcfpevgf2[16] = "GAMMA_CACHE_DIR";
const uint8_t gm_ska15gu934h1b[17] = " = gm_term_size(";
const uint8_t gm_skaj7alg7fv7e[49] = ", which ends before `break` delivers it (\302\24715.6)";
const uint8_t gm_skfniirr0r2gc[63] = "compile-time parameters are not supported in function literals";
const uint8_t gm_skgt6tmaq1pnt[5] = "tied";
const uint8_t gm_skhcthij717g7[11] = "--sysroot=";
const uint8_t gm_skhh714mlpjei[34] = "an array value cannot be extended";
const uint8_t gm_skm48m2qkkghv[116] = "gamma: the program exports no function (`#export(\"symbol\")`, \302\24719.4), so its object file would have no entry point\012";
const uint8_t gm_skolmnfc0ccbd[2] = "-";
const uint8_t gm_skpl66e1qvhab[8] = "--retry";
const uint8_t gm_skr3v6bd9t3ir[59] = "a slice bound must have an unsigned integer type, not `{}`";
const uint8_t gm_skr5vsm3evt1r[36] = "`return` needs a value of type `{}`";
const uint8_t gm_skrj4540qohca[37] = "`package` must be an array of tables";
const uint8_t gm_sktf16uersaon[9] = "typedef ";
const uint8_t gm_sl0n65k3lfps6[18] = "` is not a struct";
const uint8_t gm_sl1botv4tp1fk[58] = "`{}` has type `{}` here but `{}` in the first alternative";
const uint8_t gm_sl4ar79uq2fob[99] = "`else` follows an `if` branch or the pattern of a binding; a fallback is written `x or d` (\302\24710.4)";
const uint8_t gm_sl76l3ck7i5k4[23] = "write `struct { \342\200\246 }`";
const uint8_t gm_sl98r83mjie0f[36] = "native: a float to store is missing";
const uint8_t gm_sl9dbf0dicmme[39] = "no other module of its package uses it";
const uint8_t gm_slcnede7c2i4t[34] = "`: `rev` must be a full commit id";
const uint8_t gm_sle6a93dn88l8[26] = "`{}` is not an identifier";
const uint8_t gm_slesu34uaqc84[37] = "native: an unknown vector operation ";
const uint8_t gm_slhaa12fa8am5[24] = "`package` in `pub(\342\200\246)`";
const uint8_t gm_sljj5lb6g47i1[38] = "`{}` does not embed `{}` with `using`";
const uint8_t gm_slk4m2cppcp75[23] = "` is an operation of `";
const uint8_t gm_slkbsna7iu7da[13] = "___chkstk_ms";
const uint8_t gm_sllk0j4if03tr[11] = "gm_f_{}_{}";
const uint8_t gm_slm25hfg2udo4[8] = ") != 0)";
const uint8_t gm_slnbdrs18rons[6] = "){0})";
const uint8_t gm_slq58vfha8k9h[2] = "f";
const uint8_t gm_slstf59uevcv9[9] = "  note: ";
const uint8_t gm_slvvpj912a5bg[4] = ")0)";
const uint8_t gm_sm11d8aha2bsh[19] = "GM_LD({}, cx->env)";
const uint8_t gm_sm33suus1tf48[54] = "`.bits` can only produce plain-data types, not `{}`{}";
const uint8_t gm_sm41p5lb3vud9[17] = "__errno_location";
const uint8_t gm_sm5752b5mit4p[13] = "resume {} {}";
const uint8_t gm_sm6ioruobq064[6] = "gm_ty";
const uint8_t gm_sm7odqe0d6lgu[23] = "gm_errdefer_runs(&F.h)";
const uint8_t gm_smdscldu1a8hg[42] = "the element and the tuple members of `in`";
const uint8_t gm_smdv045psk1u8[25] = "    gm_node *cx = NULL;\012";
const uint8_t gm_smi31ifpstnmf[9] = "keyword ";
const uint8_t gm_smjth8dldg6d0[59] = "value {} is not written by any placeholder of the template";
const uint8_t gm_smlck3hjdsj0b[30] = "this value of a `#bits` field";
const uint8_t gm_smmorvjm786fv[44] = "gm_sview_at((gm_sview){{r.b, r.c, {}}}, {})";
const uint8_t gm_smn70eda48mj3[33] = "gm_safe_stack_pop(gm_cap_mark); ";
const uint8_t gm_smnk1cmb990al[7] = " *ptr;";
const uint8_t gm_smom6v4b4s28c[52] = "a spread passes a template's values only on its own";
const uint8_t gm_smpl91sh0k8v4[9] = "AllocTag";
const uint8_t gm_sn0kh110541oo[23] = "`: use `git` or `none`";
const uint8_t gm_sn1j4m1p1cnm1[83] = "a function literal that uses local variables cannot be a function pointer (\302\24711.7)";
const uint8_t gm_sn3ltks10rrv7[8] = "FreeBSD";
const uint8_t gm_sn46ieaokgrck[10] = "new_table";
const uint8_t gm_sn674iiiekfov[74] = "`subdir` of dependency `{}` must be a relative path inside the repository";
const uint8_t gm_sn6a9hn5o9dif[45] = "(gm_node *cx, const gm_type *d, gm_sview v, ";
const uint8_t gm_sn8c4o9a7lthb[28] = "stack overflow: a local of ";
const uint8_t gm_sn916351kmsu6[36] = "this placeholder needs {}, not `{}`";
const uint8_t gm_sn9b7u92b8vpk[15] = "GM_LD({}, &{})";
const uint8_t gm_sna4vk4o059d0[10] = "<default>";
const uint8_t gm_snatliogg065v[6] = " imm ";
const uint8_t gm_sncgl1t0uiqr4[17] = "StaticAssert({})";
const uint8_t gm_sneh1858d1bko[20] = "` (\302\2476.5); `.trunc(";
const uint8_t gm_snge4b9tsq8qc[8] = "bench \"";
const uint8_t gm_sngj7pcs9ksq7[8] = "thinlto";
const uint8_t gm_snkldl7hr4htt[4] = " * ";
const uint8_t gm_snpp7pgdikfns[10] = "return {}";
const uint8_t gm_snrndjerbtt58[6] = "if : ";
const uint8_t gm_snroof36h89n5[7] = "end {}";
const uint8_t gm_sns1hl83hdlcn[5] = "if (";
const uint8_t gm_snv7mc8ntub24[48] = "a boolean pattern needs a `bool`, but this is `";
const uint8_t gm_so0fjssal2up1[45] = "    return memcmp(va.p, vb.p, n * {}) == 0;\012";
const uint8_t gm_so1ub93q801tl[65] = "the Gamma language server stopped after too many internal errors";
const uint8_t gm_so2okcd9d9cgi[53] = "(field: value)` names exactly one field of the union";
const uint8_t gm_so4g53vn8c2d4[8] = "int64_t";
const uint8_t gm_so70siafe1e7a[13] = " bits, but `";
const uint8_t gm_so8oee2j1e9l0[6] = "\"))) ";
const uint8_t gm_so9452qltkdlh[27] = "gm_safe_check_str_slice(sp";
const uint8_t gm_so99jjk23jgg8[5] = "{}.o";
const uint8_t gm_so9c50giqp3gn[6] = "ppc64";
const uint8_t gm_so9ldq1i41cj2[19] = "unnecessary-parens";
const uint8_t gm_soajcqnnsnidh[57] = "checksum mismatch for package {} (expected {}, found {})";
const uint8_t gm_soccldos8ktf2[17] = "offset-of {} #{}";
const uint8_t gm_sojpmv6gl0jac[12] = "pat-bind {}";
const uint8_t gm_sopbumhmsvcgf[10] = "binary {}";
const uint8_t gm_soso4l0tj1pgt[12] = "refs/heads/";
const uint8_t gm_sp2cos6rmlsbv[51] = "__atomic_thread_fence(gm_ord[GM_LD(uint8_t, {})]);";
const uint8_t gm_sp37n01cv12uv[31] = "after `resume`: `resume(k, v)`";
const uint8_t gm_sp66nadh171v3[19] = "an untyped integer";
const uint8_t gm_sp920qd66qq8t[20] = "no values are given";
const uint8_t gm_sp9ailodohkkj[40] = "static const uint32_t {}_i[] = {{{}}};\012";
const uint8_t gm_sp9jtqh284d6q[10] = "find_live";
const uint8_t gm_spec9er6f839v[17] = "the root package";
const uint8_t gm_spgd6qbgum6c8[25] = ")code)(env, cx, NULL, a)";
const uint8_t gm_spicth2mans91[44] = "a boolean constant cannot be converted to `";
const uint8_t gm_spmkn6krbjnjh[10] = " > 0 || (";
const uint8_t gm_spnnqfjs7id3o[13] = "{}->fmt[k{}]";
const uint8_t gm_spod3tmkh25up[2] = ";";
const uint8_t gm_spoh8ft9n8oqt[4] = "Mul";
const uint8_t gm_spp2faaelnnt0[8] = "memcpy(";
const uint8_t gm_spp2t9pj35hcq[7] = " else ";
const uint8_t gm_sppn2t3g9eo6g[24] = "compiler/native/data.gm";
const uint8_t gm_spq70fpukdeb8[7] = "search";
const uint8_t gm_spracad02pj64[13] = "gm_term_size";
const uint8_t gm_spvk46905osdv[32] = "the C compiler failed on {}:\012{}";
const uint8_t gm_sq3gi0chb3cs2[3] = "id";
const uint8_t gm_sq43o0crfp05h[18] = "this pattern has ";
const uint8_t gm_sq4a10jk2jerj[51] = "{} names cannot destructure a tuple of {} elements";
const uint8_t gm_sq53ajg2dhrbb[49] = "` is visible only in the package of the module `";
const uint8_t gm_sq58pm227uuk8[53] = "`never` has no values, so `@{}` does not apply to it";
const uint8_t gm_sqebno1t889gt[33] = "cannot infer the enum type of `.";
const uint8_t gm_sqgbsg6a0o87i[32] = "`{}` requires integer constants";
const uint8_t gm_sqgvhurem2kn7[12] = "case {}: {{";
const uint8_t gm_sqi8fcv4bi7s6[10] = "element `";
const uint8_t gm_sqj30sl6emk0g[49] = "`.to` converts a float to a float type, not to `";
const uint8_t gm_sqjh8kseu4lti[6] = "rev `";
const uint8_t gm_sqk4m1hc1n4b5[49] = "`@compile_error` takes a constant string message";
const uint8_t gm_sqllcl53lfq39[10] = "term_size";
const uint8_t gm_sqmf3k0nnjf4r[4] = "_{}";
const uint8_t gm_sqmpncmbmfe90[8] = "{}.code";
const uint8_t gm_sqn4pcenn3reh[63] = "vectors are not ordered; compare lanes with `.{}(w)` (\302\2475.6.2)";
const uint8_t gm_sqp133sovb148[25] = "compiler/repl/session.gm";
const uint8_t gm_sqqej1lv0o6au[6] = "gm_gr";
const uint8_t gm_sqrd7hn8ek7nr[11] = " synthetic";
const uint8_t gm_sqrfl54mgc34i[8] = "capture";
const uint8_t gm_sqrv416075ito[3] = "Lt";
const uint8_t gm_sqs6r7f5gl2vu[26] = "static assertion failed: ";
const uint8_t gm_squr90ahaf9ht[13] = "intrinsic `@";
const uint8_t gm_sqvmq8s6lkh1c[98] = "    gm_sview vb = gm_safe_mem_view(gm_safe_val_load_ptr(b.p, b.c, b.c_len, 0), gm_safe_bytes(nb, ";
const uint8_t gm_sr29ed60si4re[7] = " fiber";
const uint8_t gm_sr2de8bl09ts8[30] = "gm_safe_heap_part({}, {}, {})";
const uint8_t gm_sr2df1mc0vbea[4] = "-O2";
const uint8_t gm_sr5dv5eplgm5r[13] = "choose_homes";
const uint8_t gm_sr5nrafa4mlm6[19] = "{} :: import \"{}\"\012";
const uint8_t gm_sr64vq6s9ci7q[35] = "`m.select(a, b)` takes vectors of ";
const uint8_t gm_sr8du5b2u9c7v[33] = "discard the value with `_ = \342\200\246`";
const uint8_t gm_sr8dujibvqj2g[82] = "`, which points outside the package; links must stay inside the package directory";
const uint8_t gm_sr8u9ifhjaq36[89] = "(GM_LD(uintptr_t, {}{} + {}) != 0 && {}GM_LD(void *, {}), GM_LD(uintptr_t, {}{} + {}){})";
const uint8_t gm_srcdse7u49kfq[9] = "__chkstk";
const uint8_t gm_srge7749e05uu[16] = "gm_safe_expose(";
const uint8_t gm_srhs1fn12neea[33] = ": the process cannot be started\012";
const uint8_t gm_srmg4242g88aq[25] = "{} = (uint8_t)({} != 0);";
const uint8_t gm_srn86a84qh2td[55] = "a fiber's argument must have a first-class type, not `";
const uint8_t gm_sru9b7joelifi[61] = "`{}` is not a type, so it has no namespace for `{}` (\302\2477.10)";
const uint8_t gm_sruees1a7v0hs[47] = "` is already declared in a scope that overlaps";
const uint8_t gm_srv4dcfccuset[3] = ")(";
const uint8_t gm_ss5hh7jobk2ar[5] = "{} B";
const uint8_t gm_ss6fel88klhb5[113] = "the variable `{}` is never assigned: declare it with `::`, converting the value with `T(e)` if it needs the type";
const uint8_t gm_ss6qrj79r47rb[70] = "a binding with a pattern that can fail must be a statement of a block";
const uint8_t gm_ss98l3viggmg6[13] = "(*({} *)a{})";
const uint8_t gm_ssc48vnvhmmnh[9] = "cstr_len";
const uint8_t gm_sshlmlg0kjl8a[19] = "(const void *)({})";
const uint8_t gm_ssiesr1bpsq78[62] = "; if you trust the package, list it in the [dependencies] of ";
const uint8_t gm_ssigpbgi88it3[4] = "Sub";
const uint8_t gm_ssiki4r0169jb[33] = " y` is ambiguous: write `try (x ";
const uint8_t gm_ssjfiacd3db12[14] = ".debug_ranges";
const uint8_t gm_sslt859lt3e1p[32] = "`k.cancel()` takes no arguments";
const uint8_t gm_ssnu9a3et1ilt[6] = "</em>";
const uint8_t gm_sso11c17kdal7[35] = " name `_`: it is not a usable name";
const uint8_t gm_sso1h04lhm0cu[32] = "`dependencies` must be an array";
const uint8_t gm_sso47q408qu33[24] = "the same as this `else`";
const uint8_t gm_sspb2rj2e032s[13] = ") == 0 || ((";
const uint8_t gm_st0l9v6pp5i7b[14] = "VolatileStore";
const uint8_t gm_st5bsv3b3beg9[22] = "(((unsigned __int128)";
const uint8_t gm_st5ie3cc6phk6[36] = "the integer does not fit in 64 bits";
const uint8_t gm_st6hj8v0h80gt[6] = " of `";
const uint8_t gm_st6to3kuud2ge[46] = "const char *file, uint32_t line, uint32_t col";
const uint8_t gm_stbtfovn5dhm4[5] = ") < ";
const uint8_t gm_stc6hgo9kskc3[8] = "{} len;";
const uint8_t gm_stgfndqo1l714[13] = "    {}{}: {}";
const uint8_t gm_stjafkt8gs4e7[13] = "a field name";
const uint8_t gm_stjfbh3ag5r41[52] = "bool {} = false; {} {} = {}({}, (uint64_t){}, &{});";
const uint8_t gm_stmsadvf54k73[3] = "`.";
const uint8_t gm_sto98il7spahj[73] = "`{}` is a compile-time parameter, whose value is not known here (\302\24716.5)";
const uint8_t gm_stol2i9gi9a35[18] = "GM_LD(void *, {})";
const uint8_t gm_str5cv7vo3ins[24] = "gm_sview_at((gm_sview){";
const uint8_t gm_stucn95m8hs6h[9] = "facts_of";
const uint8_t gm_su03its4kclfl[10] = "replace `";
const uint8_t gm_su274du674a98[38] = "library names with special characters";
const uint8_t gm_su2c9m69n1vjb[31] = "const uint8_t *ev; size_t evn;";
const uint8_t gm_su47efdfbgu1q[13] = "prepare_wasm";
const uint8_t gm_su4qhq4tf7vke[414] = "GM_NOINLINE {} {{\012    gm_node *pn = gm_find(cx, {});\012    if (!pn) gm_trap(\"no handler installed for effect `{}`\", file, line, col);\012    if (pn->kind == GM_NATIVE) {{\012        gm_sptr sp = gm_safe_val_load_ptr(a.b, a.c, {}, 0);\012        uintptr_t sn = GM_LD(uintptr_t, a.b + {});\012        gm_safe_write({}, sp, sn, file, line, col);\012    }} else {{\012        ((({})pn->clauses[{}]))(pn->env, pn->hctx, pn, a);\012    }}\012}}\012";
const uint8_t gm_su6mi500md00b[7] = "std/fs";
const uint8_t gm_su70l0sh894sa[33] = "    gm_with_end(&{}, false, {});";
const uint8_t gm_su981gl4jgjg2[3] = "){";
const uint8_t gm_suapcbuahu4i6[24] = "__atomic_load_n({}, {})";
const uint8_t gm_suendu2vrbm6r[8] = ".ptr - ";
const uint8_t gm_sug64ltbhov0m[19] = "    return false;\012";
const uint8_t gm_suh21tg0nqmfn[10] = "expected ";
const uint8_t gm_suhmdi1gd6hta[7] = "Stream";
const uint8_t gm_suiq4ou0s86ho[14] = "unknown type ";
const uint8_t gm_sulgkejn2inql[7] = "`a[i].";
const uint8_t gm_suls9doo5jh0i[11] = "snake_case";
const uint8_t gm_sun4qq3op5opf[7] = "PtrSub";
const uint8_t gm_supm0bdjhbqad[12] = "Crc32Blocks";
const uint8_t gm_suq2iqmhi931e[3] = "30";
const uint8_t gm_sut92jpq3kk88[11] = "reduce_sum";
const uint8_t gm_suuom57a6mmi7[31] = "({} \077 {} : {}({}, {}, {}, {}))";
const uint8_t gm_suvh4o70k4cg3[28] = "{}{}GM_RUN_EXPORT(gm_xt{});";
const uint8_t gm_sv242olhg8pke[13] = "mutated-copy";
const uint8_t gm_sv394jlms97cd[14] = "GM_TEMP_BYTES";
const uint8_t gm_sv50rqlelu9jb[47] = "if ({} != 0) {} = (size_t)__builtin_ctzll({});";
const uint8_t gm_sv7ptc4il3v0u[15] = "typedef struct";
const uint8_t gm_sv89nb1qmpoaj[8] = "{}.wasm";
const uint8_t gm_sv8s0ogr3iflj[8] = "\012  dir ";
const uint8_t gm_svacokl3cteo0[26] = "expected a compile-time `";
const uint8_t gm_svdd37ikql4fk[45] = "bswap requires a whole number of bytes, not ";
const uint8_t gm_svftrp7hvam92[5] = "eof\012";
const uint8_t gm_svhh21g5q0quu[25] = "    if (((uint8_t *)&r)[";
const uint8_t gm_svhvj3h6g939d[66] = "cannot mix `&`, `|` and `~` in one expression without parentheses";
const uint8_t gm_svkrgqfhch293[8] = "{} + {}";
const uint8_t gm_svkvl31jmj9ne[12] = "fs_make_dir";
const uint8_t gm_svpofgjtij7vj[4] = "pow";
const uint8_t gm_svu4pa4qq20q7[6] = "gm_pt";
const uint8_t gm_svua787vprkp6[8] = "modules";
void *const gm_hl6i2sugq9ka[] = {(void *)gm_f_for_body_thg9d1v};
void *const gm_hl7dmc8rcn19[] = {(void *)gm_f_for_body_u826c5m};
void *const gm_hl7dmc8rcn19_sso7d0d[] = {(void *)gm_f_for_body_u826c5m_sso7d0d};
void *const gm_hl7q7uc0de81[] = {(void *)gm_f_for_body_je36lnm};
void *const gm_hlavq7hvahb3[] = {(void *)gm_f_for_body_6unss51};
void *const gm_hlihi5oq6u3q[] = {(void *)gm_f_for_body_pu4l0vm};
void *const gm_hll6l7iv8cq2[] = {(void *)gm_f_for_body_ul435is};
void *const gm_hlogo4pcl5em[] = {(void *)gm_f_args_6h3q549, (void *)gm_f_var_vamklqg, (void *)gm_f_exit_3f2ui1h};
void *const gm_hlqm5bbp9520_sso7d0d[] = {(void *)gm_f_for_body_jla4pqb_sso7d0d};
void *const gm_hlu5s3smv1dg[] = {(void *)gm_f_for_body_mjh4l2m};
