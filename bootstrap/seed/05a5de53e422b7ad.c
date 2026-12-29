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
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { __int128 f0; } gm_tpl3q6e8s9qo1;
typedef struct { unsigned __int128 f0; } gm_tsn2omssg6cpf;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; uint64_t f2; gm_b16_8 f3; } gm_t2jeg3bg7sfqa;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_t617vr72bd7b3;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(u64, u64, u64, u64)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_ttovhfee8mf28 f0; uint8_t f1; uint8_t pe[3]; } gm_tg5lql6itufk7;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tpl3q6e8s9qo1) == 16 && _Alignof(gm_tpl3q6e8s9qo1) == 16 && offsetof(gm_tpl3q6e8s9qo1, f0) == 0, "layout of `(i128,)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsn2omssg6cpf) == 16 && _Alignof(gm_tsn2omssg6cpf) == 16 && offsetof(gm_tsn2omssg6cpf, f0) == 0, "layout of `(u128,)`");
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(u8, u32)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; uint8_t v1; } f1; } gm_t1ec8br9ddkav;
_Static_assert(sizeof(gm_t2jeg3bg7sfqa) == 40 && _Alignof(gm_t2jeg3bg7sfqa) == 8 && offsetof(gm_t2jeg3bg7sfqa, f0) == 0 && offsetof(gm_t2jeg3bg7sfqa, f1) == 8 && offsetof(gm_t2jeg3bg7sfqa, f2) == 16 && offsetof(gm_t2jeg3bg7sfqa, f3) == 24, "layout of `Seq`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_tcmkompbl09il f0; uint8_t f1; uint8_t pe[7]; } gm_t57euh612ligr;
_Static_assert(sizeof(gm_t617vr72bd7b3) == 16 && _Alignof(gm_t617vr72bd7b3) == 8 && offsetof(gm_t617vr72bd7b3, f0) == 0 && offsetof(gm_t617vr72bd7b3, f1) == 8, "layout of `DirEntry`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; } f1; } gm_tcfa6l7reoosn;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tg5lql6itufk7) == 12 && _Alignof(gm_tg5lql6itufk7) == 4 && offsetof(gm_tg5lql6itufk7, f0) == 0 && offsetof(gm_tg5lql6itufk7, f1) == 8, "layout of `?(signed: bool, bits: u32)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; gm_t2jeg3bg7sfqa v1; } f1; } gm_tmc91gv7n9c0i;
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2lqu8jsj511d v0; gm_t617vr72bd7b3 v1; gm_t66j1im9ip128 v2; gm_t2lqu8jsj511d v3; uint64_t v4; gm_t617vr72bd7b3 v5; } f1; } gm_tpekhfs32op0f;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_t1ec8br9ddkav) == 32 && _Alignof(gm_t1ec8br9ddkav) == 8 && offsetof(gm_t1ec8br9ddkav, f0) == 0 && offsetof(gm_t1ec8br9ddkav, f1) == 8, "layout of `Flow!bool`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t57euh612ligr) == 32 && _Alignof(gm_t57euh612ligr) == 8 && offsetof(gm_t57euh612ligr, f0) == 0 && offsetof(gm_t57euh612ligr, f1) == 24, "layout of `?BitsLayout`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tpekhfs32op0f v0; gm_b16_8 v1; } f1; } gm_t934k1j7u70ct;
_Static_assert(sizeof(gm_tcfa6l7reoosn) == 32 && _Alignof(gm_tcfa6l7reoosn) == 8 && offsetof(gm_tcfa6l7reoosn, f0) == 0 && offsetof(gm_tcfa6l7reoosn, f1) == 8, "layout of `Flow!()`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tmc91gv7n9c0i) == 48 && _Alignof(gm_tmc91gv7n9c0i) == 8 && offsetof(gm_tmc91gv7n9c0i, f0) == 0 && offsetof(gm_tmc91gv7n9c0i, f1) == 8, "layout of `Flow!Seq`");
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tpekhfs32op0f) == 40 && _Alignof(gm_tpekhfs32op0f) == 8 && offsetof(gm_tpekhfs32op0f, f0) == 0 && offsetof(gm_tpekhfs32op0f, f1) == 8, "layout of `MemError`");
_Static_assert(sizeof(gm_t934k1j7u70ct) == 48 && _Alignof(gm_t934k1j7u70ct) == 8 && offsetof(gm_t934k1j7u70ct, f0) == 0 && offsetof(gm_t934k1j7u70ct, f1) == 8, "layout of `MemError![]u8`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
struct gm_fr_aligned_q6sor4h {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_binop_nrsq3mp {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_bytes_equal_cksjlgj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_cmp_op_mflafbf {
    gm_frame h;
    gm_t1ec8br9ddkav ret;
};
struct gm_fr_contains_nugmipn {
    gm_frame h;
    gm_t2jeg3bg7sfqa l6; /* s */
    gm_t1ec8br9ddkav ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_equal_e5vf82h {
    gm_frame h;
    gm_t2jeg3bg7sfqa l19; /* sa */
    gm_t2jeg3bg7sfqa l20; /* sb */
    gm_tpautr4br7h3l l38; /* def */
    gm_t1ec8br9ddkav ret;
};
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_float_lanes_jiq4jkd {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_format_9qvncot {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_aib5qn5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_b946o7j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bvot0a7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_dmukbli {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gd3p27d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h8e7ps1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_kfcf8tk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ra7pont {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_t9egg9a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vno937p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vqmfrgb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_int_pg7p4gc {
    gm_frame h;
    unsigned __int128 ret;
};
struct gm_fr_get_u64_tgpb2vh {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_invalid_tag_1gif354 {
    gm_frame h;
    gm_t76123gfet73g ret;
};
struct gm_fr_invalid_tag_text_f3l5hi7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_is_cmp_r2i4hv9 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_htv6093 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_ld4_lj8nmpt {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ld8_ecs41ho {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_less_nbfe87l {
    gm_frame h;
    gm_t2jeg3bg7sfqa l14; /* sa */
    gm_t2jeg3bg7sfqa l15; /* sb */
    gm_t1ec8br9ddkav ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mem_trap_ecogko0 {
    gm_frame h;
    gm_tpekhfs32op0f l2; /* e */
    gm_t76123gfet73g ret;
};
struct gm_fr_offsets_qpt7c30 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_op_sym_6olbepb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_payload_offset_la0c8ft {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_ptr_of_b77b4c9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_rd_word_8flcq6o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_read_u6r4vns {
    gm_frame h;
    gm_t934k1j7u70ct ret;
};
struct gm_fr_seq_of_ifahtjs {
    gm_frame h;
    gm_tpekhfs32op0f l10; /* e */
    gm_tmc91gv7n9c0i ret;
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
struct gm_fr_st4_38u38jn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_st8_6aops52 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unop_qamfooj {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_view_qalkbv1 {
    gm_frame h;
    void * ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void * gm_f_adt_of_8k5vqud(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_aligned_q6sor4h(uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_binop_nrsq3mp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_ts6oqppjh0ba3 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7, gm_b16_8 a8);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_struct_ty_22ue20s(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_bytes_equal_cksjlgj(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_checked_overflow_ma1bm1g(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_cmp_op_mflafbf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_ts6oqppjh0ba3 a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_contains_nugmipn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) void gm_f_equal_e5vf82h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_fault_u31b92l(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3, uint8_t a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_field_bytes_bhivr4s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, uint32_t a3);
__attribute__((aligned(4))) gm_tfbnciphf3261 gm_f_field_layout_h34salb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) uint8_t gm_f_float_lanes_jiq4jkd(void * a0, gm_ts6oqppjh0ba3 a1, uint16_t a2, uint64_t a3, gm_b16_8 a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_74pd3in(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qvncot(void *env, gm_node *cx, gm_node *inst, gm_tpl3q6e8s9qo1 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aib5qn5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_b3uc2q7(void *env, gm_node *cx, gm_node *inst, gm_tpl3q6e8s9qo1 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_b946o7j(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bvot0a7(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dmukbli(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gd3p27d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h8e7ps1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kfcf8tk(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mnuav4d(void *env, gm_node *cx, gm_node *inst, gm_tsn2omssg6cpf a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ra7pont(void *env, gm_node *cx, gm_node *inst, gm_tsn2omssg6cpf a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t9egg9a(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vno937p(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vqmfrgb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) double gm_f_get_float_grmhlm4(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_get_int_pg7p4gc(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_get_uint_bq8c4b7(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_int_binop_qrbogd9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_ts6oqppjh0ba3 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7, gm_b16_8 a8);
__attribute__((aligned(4))) gm_tg5lql6itufk7 gm_f_int_info_ulcevdv(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) __int128 gm_f_int_lo_i8jbm6e(uint32_t a0);
__attribute__((aligned(4))) void gm_f_invalid_tag_1gif354(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_invalid_tag_text_f3l5hi7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint8_t gm_f_is_cmp_r2i4hv9(gm_ts6oqppjh0ba3 a0);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld4_lj8nmpt(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld8_ecs41ho(void * a0);
__attribute__((aligned(4))) void gm_f_less_nbfe87l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_mem_message_e0go901(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_mem_trap_ecogko0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
__attribute__((aligned(4))) unsigned __int128 gm_f_num_ext_348kmbu(uint8_t a0, uint32_t a1, unsigned __int128 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_qpt7c30(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_op_sym_6olbepb(gm_ts6oqppjh0ba3 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_opt_payload_1pbnobb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_opt_present_lb4i2ip(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_payload_offset_la0c8ft(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_put_float_fiad72d(void * a0, gm_csguankko4lmhd a1, double a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_put_uint_cddin99(void * a0, gm_b16_8 a1, unsigned __int128 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_read_u6r4vns(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) uint8_t gm_f_res_is_err_8jbgndp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_res_payload_pb2hcmh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_seq_of_ifahtjs(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_slice_parts_1se5hu4(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st4_38u38jn(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st8_6aops52(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_trap_qh84l9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_union_def_h8mvf4t(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_unop_qamfooj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_variant_index_s2p6fs4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3);
extern const uint8_t gm_s02ru83e3fffc[3];
extern const uint8_t gm_s121p29851qjl[39];
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s2aq94adogrjl[35];
extern const uint8_t gm_s2u5posfkbgnq[2];
extern const uint8_t gm_s3ijb9gbhdbib[27];
extern const uint8_t gm_s43cq4krigs2b[10];
extern const uint8_t gm_s4du6i4h6s7qo[32];
extern const uint8_t gm_s4g3cajt15dmi[3];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s6s96daqmhcs9[2];
extern const uint8_t gm_s7ah1q5ah26rj[12];
extern const uint8_t gm_s9hi985r6f61m[3];
extern const uint8_t gm_sa2pnk1jujp5p[23];
extern const uint8_t gm_sa831sfid0hf3[2];
extern const uint8_t gm_sajhum9b4nr96[2];
extern const uint8_t gm_sbf8eactntf1g[21];
extern const uint8_t gm_sc6st5mdtp49u[16];
extern const uint8_t gm_seue7mq07v0oc[6];
extern const uint8_t gm_shes0dtqt9sqq[28];
extern const uint8_t gm_si62ejtp0vbct[3];
extern const uint8_t gm_siamquc19uikr[2];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_sm5be4659ulci[2];
extern const uint8_t gm_smerqm8g793l6[2];
extern const uint8_t gm_sqks3pnobj8kr[36];
extern const uint8_t gm_sqp26euqk4rkd[16];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src6unagr666v56[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcj10g653a00lt[];
extern const char gm_srcnqtpfma6qe4a[];
extern const char gm_srcq7ohh8h77bn7[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ssa1hve63tj2e[21];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const uint8_t gm_sufif7dqc1pm3[17];
extern const gm_tmpl gm_tpl46q9qc00shi4;
extern const gm_tmpl gm_tplaq7jlj8i0s87;
extern const gm_tmpl gm_tplcnvlhj00qs0h;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tpllaurt6qemv8q;
extern const gm_tmpl gm_tplmn77qas0g7s4;
extern const gm_tmpl gm_tpln38mjgenps81;
extern const gm_tmpl gm_tploui9f30uh460;
extern const gm_tmpl gm_tplr2tuff1mvdst;
extern const gm_tmpl gm_tplsm5f7cplsvdp;
extern const gm_tmpl gm_tplvl1jqbb33ag2;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_aligned_q6sor4h(uint64_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_aligned_q6sor4h F;
    uint64_t gm_l0; /* addr */
    uint64_t gm_l1; /* align */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    uint8_t t3 = (t2 <= ((uint64_t)1ULL));
    if (t3) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    uint64_t t4 = gm_l1;
    uint64_t t5 = gm_l1;
    uint64_t x8 = t5;
    uint64_t r6 = (uint64_t)(x8 - ((uint64_t)1ULL)); bool o7 = r6 > x8;
    if (o7) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 200, 17);
    uint64_t t9 = r6;
    uint64_t t10 = (uint64_t)(t4 & t9);
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        uint64_t t12 = gm_l0;
        uint64_t t13 = gm_l1;
        uint64_t x16 = t13;
        uint64_t r14 = (uint64_t)(x16 - ((uint64_t)1ULL)); bool o15 = r14 > x16;
        if (o15) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 200, 50);
        uint64_t t17 = r14;
        uint64_t t18 = (uint64_t)(t12 & t17);
        uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
        F.ret = t19;
        goto gm_fret;
    }
    uint64_t t20 = gm_l0;
    uint64_t t21 = gm_l1;
    if (t21 == 0) gm_trap("division by zero", gm_srcq7ohh8h77bn7, 201, 5);
    uint64_t t22 = (uint64_t)(t20 % t21);
    uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
    F.ret = t23;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9qvncot(void *env, gm_node *cx, gm_node *inst, gm_tpl3q6e8s9qo1 a0) {
    struct gm_fr_format_9qvncot F;
    gm_tpl3q6e8s9qo1 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tpl3q6e8s9qo1 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_b3uc2q7((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aib5qn5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_aib5qn5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s121p29851qjl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplr2tuff1mvdst), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_b946o7j(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_b946o7j F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shes0dtqt9sqq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmn77qas0g7s4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bvot0a7(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_bvot0a7 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2aq94adogrjl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(34));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpln38mjgenps81), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dmukbli(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dmukbli F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4du6i4h6s7qo));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(31));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplcnvlhj00qs0h), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gd3p27d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gd3p27d F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssa1hve63tj2e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplaq7jlj8i0s87), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h8e7ps1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h8e7ps1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc6st5mdtp49u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvl1jqbb33ag2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kfcf8tk(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kfcf8tk F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3ijb9gbhdbib));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(26));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tploui9f30uh460), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ra7pont(void *env, gm_node *cx, gm_node *inst, gm_tsn2omssg6cpf a0) {
    struct gm_fr_format_ra7pont F;
    gm_tsn2omssg6cpf gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tsn2omssg6cpf t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_mnuav4d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t9egg9a(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_t9egg9a F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqks3pnobj8kr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_74pd3in((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsm5f7cplsvdp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vno937p(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vno937p F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sufif7dqc1pm3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl46q9qc00shi4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vqmfrgb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vqmfrgb F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbf8eactntf1g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllaurt6qemv8q), t3);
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
inline __attribute__((aligned(4))) unsigned __int128 gm_f_get_int_pg7p4gc(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_int_pg7p4gc F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* b */
    unsigned __int128 gm_l3; /* v */
    gm_ttovhfee8mf28 gm_l4; /* info */
    GM_STACK_CHECK_SHALLOW(&F, 222u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = a2;
    gm_tg5lql6itufk7 gm_l5;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l2;
    unsigned __int128 t4 = gm_f_get_uint_bq8c4b7(t2, t3);
    gm_l3 = t4;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_tg5lql6itufk7 t7 = gm_f_int_info_ulcevdv(t5, GM_CONV(gm_csguankko4lmhd, t6));
    gm_l5 = t7;
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
    if (t8) {
        gm_ttovhfee8mf28 t9 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l5));
        gm_l4 = t9;
    } else {
        unsigned __int128 t10 = gm_l3;
        F.ret = t10;
        goto gm_fret;
    }
    uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&gm_l4));
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
    unsigned __int128 t13 = gm_l3;
    unsigned __int128 t14 = gm_f_num_ext_348kmbu(t11, t12, t13);
    F.ret = t14;
    goto gm_fret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld4_lj8nmpt(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ld4_lj8nmpt F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint64_t t4 = (uint64_t)t3;
    void * t5 = gm_l0;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1));
    uint64_t t7 = (uint64_t)t6;
    unsigned __int128 n8 = (unsigned __int128)((uint64_t)8ULL);
    if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_src6unagr666v56, 273, 50);
    uint64_t r9 = (uint64_t)((uint64_t)t7 << (int)n8);
    bool o10 = (uint64_t)(r9 >> (int)n8) != t7;
    if (o10) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 273, 50);
    uint64_t t11 = r9;
    uint64_t t12 = (uint64_t)(t4 | t11);
    void * t13 = gm_l0;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)((uint64_t)2ULL) * 1));
    uint64_t t15 = (uint64_t)t14;
    unsigned __int128 n16 = (unsigned __int128)((uint64_t)16ULL);
    if (n16 >= 64) gm_trap_shift((uint64_t)n16, "u64", gm_src6unagr666v56, 273, 69);
    uint64_t r17 = (uint64_t)((uint64_t)t15 << (int)n16);
    bool o18 = (uint64_t)(r17 >> (int)n16) != t15;
    if (o18) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 273, 69);
    uint64_t t19 = r17;
    uint64_t t20 = (uint64_t)(t12 | t19);
    void * t21 = gm_l0;
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)((uint64_t)3ULL) * 1));
    uint64_t t23 = (uint64_t)t22;
    unsigned __int128 n24 = (unsigned __int128)((uint64_t)24ULL);
    if (n24 >= 64) gm_trap_shift((uint64_t)n24, "u64", gm_src6unagr666v56, 273, 89);
    uint64_t r25 = (uint64_t)((uint64_t)t23 << (int)n24);
    bool o26 = (uint64_t)(r25 >> (int)n24) != t23;
    if (o26) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 273, 89);
    uint64_t t27 = r25;
    uint64_t t28 = (uint64_t)(t20 | t27);
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld8_ecs41ho(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ld8_ecs41ho F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint64_t t4 = (uint64_t)t3;
    void * t5 = gm_l0;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1));
    uint64_t t7 = (uint64_t)t6;
    unsigned __int128 n8 = (unsigned __int128)((uint64_t)8ULL);
    if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_src6unagr666v56, 276, 50);
    uint64_t r9 = (uint64_t)((uint64_t)t7 << (int)n8);
    bool o10 = (uint64_t)(r9 >> (int)n8) != t7;
    if (o10) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 50);
    uint64_t t11 = r9;
    uint64_t t12 = (uint64_t)(t4 | t11);
    void * t13 = gm_l0;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)((uint64_t)2ULL) * 1));
    uint64_t t15 = (uint64_t)t14;
    unsigned __int128 n16 = (unsigned __int128)((uint64_t)16ULL);
    if (n16 >= 64) gm_trap_shift((uint64_t)n16, "u64", gm_src6unagr666v56, 276, 69);
    uint64_t r17 = (uint64_t)((uint64_t)t15 << (int)n16);
    bool o18 = (uint64_t)(r17 >> (int)n16) != t15;
    if (o18) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 69);
    uint64_t t19 = r17;
    uint64_t t20 = (uint64_t)(t12 | t19);
    void * t21 = gm_l0;
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)((uint64_t)3ULL) * 1));
    uint64_t t23 = (uint64_t)t22;
    unsigned __int128 n24 = (unsigned __int128)((uint64_t)24ULL);
    if (n24 >= 64) gm_trap_shift((uint64_t)n24, "u64", gm_src6unagr666v56, 276, 89);
    uint64_t r25 = (uint64_t)((uint64_t)t23 << (int)n24);
    bool o26 = (uint64_t)(r25 >> (int)n24) != t23;
    if (o26) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 89);
    uint64_t t27 = r25;
    uint64_t t28 = (uint64_t)(t20 | t27);
    void * t29 = gm_l0;
    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t29) + (uintptr_t)((uint64_t)4ULL) * 1));
    uint64_t t31 = (uint64_t)t30;
    unsigned __int128 n32 = (unsigned __int128)((uint64_t)32ULL);
    if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_src6unagr666v56, 276, 109);
    uint64_t r33 = (uint64_t)((uint64_t)t31 << (int)n32);
    bool o34 = (uint64_t)(r33 >> (int)n32) != t31;
    if (o34) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 109);
    uint64_t t35 = r33;
    uint64_t t36 = (uint64_t)(t28 | t35);
    void * t37 = gm_l0;
    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)t37) + (uintptr_t)((uint64_t)5ULL) * 1));
    uint64_t t39 = (uint64_t)t38;
    unsigned __int128 n40 = (unsigned __int128)((uint64_t)40ULL);
    if (n40 >= 64) gm_trap_shift((uint64_t)n40, "u64", gm_src6unagr666v56, 276, 129);
    uint64_t r41 = (uint64_t)((uint64_t)t39 << (int)n40);
    bool o42 = (uint64_t)(r41 >> (int)n40) != t39;
    if (o42) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 129);
    uint64_t t43 = r41;
    uint64_t t44 = (uint64_t)(t36 | t43);
    void * t45 = gm_l0;
    uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)t45) + (uintptr_t)((uint64_t)6ULL) * 1));
    uint64_t t47 = (uint64_t)t46;
    unsigned __int128 n48 = (unsigned __int128)((uint64_t)48ULL);
    if (n48 >= 64) gm_trap_shift((uint64_t)n48, "u64", gm_src6unagr666v56, 276, 149);
    uint64_t r49 = (uint64_t)((uint64_t)t47 << (int)n48);
    bool o50 = (uint64_t)(r49 >> (int)n48) != t47;
    if (o50) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 149);
    uint64_t t51 = r49;
    uint64_t t52 = (uint64_t)(t44 | t51);
    void * t53 = gm_l0;
    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)t53) + (uintptr_t)((uint64_t)7ULL) * 1));
    uint64_t t55 = (uint64_t)t54;
    unsigned __int128 n56 = (unsigned __int128)((uint64_t)56ULL);
    if (n56 >= 64) gm_trap_shift((uint64_t)n56, "u64", gm_src6unagr666v56, 276, 169);
    uint64_t r57 = (uint64_t)((uint64_t)t55 << (int)n56);
    bool o58 = (uint64_t)(r57 >> (int)n56) != t55;
    if (o58) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 276, 169);
    uint64_t t59 = r57;
    uint64_t t60 = (uint64_t)(t52 | t59);
    F.ret = t60;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) void gm_f_mem_trap_ecogko0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_mem_trap_ecogko0 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_mem_message_e0go901((void *)NULL, cx, NULL, &(*(gm_tpekhfs32op0f *)((uint8_t *)a2)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_trap_qh84l9d((void *)&(*(gm_t76123gfet73g *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_qpt7c30(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_offsets_qpt7c30 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 16));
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
inline __attribute__((aligned(4))) uint64_t gm_f_payload_offset_la0c8ft(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_payload_offset_la0c8ft F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* offs */
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t6 = (t5 > ((uint64_t)1ULL));
    if (t6) {
        void * t7 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + (uintptr_t)((uint64_t)1ULL) * 8));
        gm_l3 = t9;
    } else {
        gm_l3 = ((uint64_t)0ULL);
    }
    uint64_t t10 = gm_l3;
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
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ptr_of_b77b4c9 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 104));
    uint64_t t7 = gm_f_us_cuv01fp(t6);
    uint64_t t8 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t4) gm_trap_slice(t8, t9, t4, gm_srcnqtpfma6qe4a, 91, 68);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t3 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    uint64_t t12 = gm_f_get_u64_tgpb2vh(t2, t11);
    F.ret = t12;
    goto gm_fret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_read_u6r4vns(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_read_u6r4vns F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint64_t gm_l3; /* align */
    void * gm_l4; /* p */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l5;
    {
        {
            uint64_t t6 = gm_l2;
            uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
            if (!t7) {
                goto gm_lb2;
            }
            uint64_t t8 = gm_l3;
            uint8_t t9 = (t8 <= ((uint64_t)1ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10 = gm_f_empty_slice_ijtp9lo();
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t10);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    uint64_t t11 = gm_l1;
    uint64_t t12 = gm_l3;
    uint8_t t13 = gm_f_aligned_q6sor4h(t11, t12);
    if (t13) {
        {
            {
                void * t14 = gm_l0;
                uint64_t t15 = gm_l1;
                uint64_t t16 = gm_l2;
                void * t17 = gm_f_view_qalkbv1(t14, t15, t16, ((uint8_t)0));
                gm_l5 = t17;
                uint8_t t18 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                if (!t18) {
                    goto gm_lb4;
                }
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l5));
                gm_l4 = t19;
                void * t20 = gm_l4;
                uint64_t t21 = gm_l2;
                uint64_t t22 = gm_f_us_cuv01fp(t21);
                uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t24);
                goto gm_fdone;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        void * t25 = gm_l0;
        uint64_t t26 = gm_l1;
        uint64_t t27 = gm_l2;
        uint64_t t28 = gm_l3;
        gm_tpekhfs32op0f t29;
        gm_f_fault_u31b92l((void *)&t29, t25, t26, t27, t28, ((uint8_t)0));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 1;
        GM_ST(gm_tpekhfs32op0f, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t29);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st4_38u38jn(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st4_38u38jn F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint8_t t4 = (uint8_t)t3;
    GM_ST(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1), t4);
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    unsigned __int128 n7 = (unsigned __int128)((uint64_t)8ULL);
    if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_src6unagr666v56, 290, 13);
    uint64_t t8 = (uint64_t)(t6 >> (int)n7);
    uint8_t t9 = (uint8_t)t8;
    GM_ST(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1), t9);
    void * t10 = gm_l0;
    uint64_t t11 = gm_l1;
    unsigned __int128 n12 = (unsigned __int128)((uint64_t)16ULL);
    if (n12 >= 64) gm_trap_shift((uint64_t)n12, "u64", gm_src6unagr666v56, 291, 13);
    uint64_t t13 = (uint64_t)(t11 >> (int)n12);
    uint8_t t14 = (uint8_t)t13;
    GM_ST(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)2ULL) * 1), t14);
    void * t15 = gm_l0;
    uint64_t t16 = gm_l1;
    unsigned __int128 n17 = (unsigned __int128)((uint64_t)24ULL);
    if (n17 >= 64) gm_trap_shift((uint64_t)n17, "u64", gm_src6unagr666v56, 292, 13);
    uint64_t t18 = (uint64_t)(t16 >> (int)n17);
    uint8_t t19 = (uint8_t)t18;
    GM_ST(uint8_t, (((uint8_t *)t15) + (uintptr_t)((uint64_t)3ULL) * 1), t19);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st8_6aops52(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st8_6aops52 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint8_t t4 = (uint8_t)t3;
    GM_ST(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1), t4);
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    unsigned __int128 n7 = (unsigned __int128)((uint64_t)8ULL);
    if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_src6unagr666v56, 298, 13);
    uint64_t t8 = (uint64_t)(t6 >> (int)n7);
    uint8_t t9 = (uint8_t)t8;
    GM_ST(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1), t9);
    void * t10 = gm_l0;
    uint64_t t11 = gm_l1;
    unsigned __int128 n12 = (unsigned __int128)((uint64_t)16ULL);
    if (n12 >= 64) gm_trap_shift((uint64_t)n12, "u64", gm_src6unagr666v56, 299, 13);
    uint64_t t13 = (uint64_t)(t11 >> (int)n12);
    uint8_t t14 = (uint8_t)t13;
    GM_ST(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)2ULL) * 1), t14);
    void * t15 = gm_l0;
    uint64_t t16 = gm_l1;
    unsigned __int128 n17 = (unsigned __int128)((uint64_t)24ULL);
    if (n17 >= 64) gm_trap_shift((uint64_t)n17, "u64", gm_src6unagr666v56, 300, 13);
    uint64_t t18 = (uint64_t)(t16 >> (int)n17);
    uint8_t t19 = (uint8_t)t18;
    GM_ST(uint8_t, (((uint8_t *)t15) + (uintptr_t)((uint64_t)3ULL) * 1), t19);
    void * t20 = gm_l0;
    uint64_t t21 = gm_l1;
    unsigned __int128 n22 = (unsigned __int128)((uint64_t)32ULL);
    if (n22 >= 64) gm_trap_shift((uint64_t)n22, "u64", gm_src6unagr666v56, 301, 13);
    uint64_t t23 = (uint64_t)(t21 >> (int)n22);
    uint8_t t24 = (uint8_t)t23;
    GM_ST(uint8_t, (((uint8_t *)t20) + (uintptr_t)((uint64_t)4ULL) * 1), t24);
    void * t25 = gm_l0;
    uint64_t t26 = gm_l1;
    unsigned __int128 n27 = (unsigned __int128)((uint64_t)40ULL);
    if (n27 >= 64) gm_trap_shift((uint64_t)n27, "u64", gm_src6unagr666v56, 302, 13);
    uint64_t t28 = (uint64_t)(t26 >> (int)n27);
    uint8_t t29 = (uint8_t)t28;
    GM_ST(uint8_t, (((uint8_t *)t25) + (uintptr_t)((uint64_t)5ULL) * 1), t29);
    void * t30 = gm_l0;
    uint64_t t31 = gm_l1;
    unsigned __int128 n32 = (unsigned __int128)((uint64_t)48ULL);
    if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_src6unagr666v56, 303, 13);
    uint64_t t33 = (uint64_t)(t31 >> (int)n32);
    uint8_t t34 = (uint8_t)t33;
    GM_ST(uint8_t, (((uint8_t *)t30) + (uintptr_t)((uint64_t)6ULL) * 1), t34);
    void * t35 = gm_l0;
    uint64_t t36 = gm_l1;
    unsigned __int128 n37 = (unsigned __int128)((uint64_t)56ULL);
    if (n37 >= 64) gm_trap_shift((uint64_t)n37, "u64", gm_src6unagr666v56, 304, 13);
    uint64_t t38 = (uint64_t)(t36 >> (int)n37);
    uint8_t t39 = (uint8_t)t38;
    GM_ST(uint8_t, (((uint8_t *)t35) + (uintptr_t)((uint64_t)7ULL) * 1), t39);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_view_qalkbv1 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint8_t gm_l3; /* write */
    uint64_t gm_l4; /* p */
    void * gm_l5; /* pg */
    void * gm_l6; /* ss */
    uint64_t gm_l7; /* rel */
    uint64_t gm_l8; /* i */
    void * gm_l9; /* s */
    uint64_t gm_l10; /* off */
    GM_STACK_CHECK_SHALLOW(&F, 514u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 40));
    uint64_t t5 = (uint64_t)((uint64_t)t2 - (uint64_t)t4);
    unsigned __int128 n6 = (unsigned __int128)((uint64_t)12ULL);
    if (n6 >= 64) gm_trap_shift((uint64_t)n6, "u64", gm_srcq7ohh8h77bn7, 209, 10);
    uint64_t t7 = (uint64_t)(t5 >> (int)n6);
    gm_l4 = t7;
    uint64_t t8 = gm_l4;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
    uint64_t t11 = (uint64_t)t10;
    uint8_t t12 = (t8 >= t11);
    if (t12) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    uint64_t t15 = gm_l4;
    uint64_t t16 = gm_f_us_cuv01fp(t15);
    void * t17 = (void *)(((uint8_t *)t14) + (uintptr_t)t16 * 32);
    gm_l5 = t17;
    void * t18 = gm_l5;
    uint8_t t19 = (uint8_t)(GM_LD(void *, ((uint8_t *)t18)) != 0);
    if (t19) {
        void * t20 = GM_LD(void *, ((uint8_t *)t18));
        gm_l6 = t20;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    void * t22 = gm_l5;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 8));
    uint64_t x26 = t21;
    uint64_t r24 = (uint64_t)(x26 - t23); bool o25 = r24 > x26;
    if (o25) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 213, 12);
    uint64_t t27 = r24;
    gm_l7 = t27;
    uint64_t t28 = gm_l7;
    void * t29 = gm_l5;
    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 16));
    unsigned __int128 n31 = (unsigned __int128)t30;
    if (n31 >= 64) gm_trap_shift((uint64_t)n31, "u64", gm_srcq7ohh8h77bn7, 214, 10);
    uint64_t t32 = (uint64_t)(t28 >> (int)n31);
    gm_l8 = t32;
    void * t33 = gm_l6;
    uint64_t t34 = gm_l8;
    uint64_t t35 = gm_f_us_cuv01fp(t34);
    void * t36 = (void *)(((uint8_t *)t33) + (uintptr_t)t35 * 24);
    gm_l9 = t36;
    uint64_t t37 = gm_l7;
    uint64_t t38 = gm_l8;
    void * t39 = gm_l5;
    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
    unsigned __int128 n41 = (unsigned __int128)t40;
    if (n41 >= 64) gm_trap_shift((uint64_t)n41, "u64", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t r42 = (uint64_t)((uint64_t)t38 << (int)n41);
    bool o43 = (uint64_t)(r42 >> (int)n41) != t38;
    if (o43) gm_trap("integer overflow in `<<`", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t t44 = r42;
    uint64_t x47 = t37;
    uint64_t r45 = (uint64_t)(x47 - t44); bool o46 = r45 > x47;
    if (o46) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 216, 12);
    uint64_t t48 = r45;
    gm_l10 = t48;
    void * t49 = gm_l9;
    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t49) + 17));
    uint8_t t51 = (uint8_t)!t50;
    if (t51) {
        gm_l13 = ((uint8_t)1);
    } else {
        uint64_t t52 = gm_l2;
        void * t53 = gm_l9;
        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 8));
        uint8_t t55 = (t52 > t54);
        gm_l13 = t55;
    }
    uint8_t t56 = gm_l13;
    if (t56) {
        gm_l12 = ((uint8_t)1);
    } else {
        uint64_t t57 = gm_l10;
        void * t58 = gm_l9;
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t58) + 8));
        uint64_t t60 = gm_l2;
        uint64_t x63 = t59;
        uint64_t r61 = (uint64_t)(x63 - t60); bool o62 = r61 > x63;
        if (o62) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 217, 44);
        uint64_t t64 = r61;
        uint8_t t65 = (t57 > t64);
        gm_l12 = t65;
    }
    uint8_t t66 = gm_l12;
    if (t66) {
        gm_l11 = ((uint8_t)1);
    } else {
        uint8_t t67 = gm_l3;
        if (t67) {
            void * t68 = gm_l9;
            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t68) + 18));
            uint8_t t70 = (uint8_t)!t69;
            gm_l14 = t70;
        } else {
            gm_l14 = ((uint8_t)0);
        }
        uint8_t t71 = gm_l14;
        gm_l11 = t71;
    }
    uint8_t t72 = gm_l11;
    if (t72) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t73 = gm_l9;
    void * t74 = GM_LD(void *, ((uint8_t *)t73));
    uint64_t t75 = gm_l10;
    uint64_t t76 = gm_f_us_cuv01fp(t75);
    void * t77 = (void *)(((uint8_t *)t74) + (uintptr_t)t76 * 1);
    void * t78 = t77;
    F.ret = t78;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_binop_nrsq3mp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_ts6oqppjh0ba3 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7, gm_b16_8 a8) {
    struct gm_fr_binop_nrsq3mp F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_ts6oqppjh0ba3 gm_l2; /* op */
    gm_t88rcucg1b7uk gm_l3; /* lt */
    gm_t88rcucg1b7uk gm_l4; /* rt */
    gm_t88rcucg1b7uk gm_l5; /* res_ty */
    gm_b16_8 gm_l6; /* x */
    gm_b16_8 gm_l7; /* y */
    gm_b16_8 gm_l8; /* dst */
    uint8_t gm_l9; /* v */
    double gm_l10; /* p */
    double gm_l11; /* q */
    double gm_l12; /* r */
    uint64_t gm_l13; /* n */
    gm_t88rcucg1b7uk gm_l14; /* elem */
    uint64_t gm_l15; /* esz */
    uint8_t gm_l16; /* scalar_r */
    uint16_t gm_l17; /* w */
    gm_t88rcucg1b7uk gm_l18; /* ety */
    uint8_t gm_l19; /* is_mask */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* i */
    gm_b16_8 gm_l23; /* xs */
    gm_b16_8 gm_l24; /* ys */
    gm_b16_8 gm_l25; /* ds */
    gm_t88rcucg1b7uk gm_l26; /* u */
    GM_STACK_CHECK(&F, 2508u);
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
    gm_l8 = a8;
    gm_t1ec8br9ddkav gm_l27;
    uint8_t gm_l28;
    gm_tcfa6l7reoosn gm_l29;
    gm_tlehlk3mrhb8h gm_l30;
    gm_tlehlk3mrhb8h gm_l31;
    gm_tlehlk3mrhb8h gm_l32;
    uint8_t gm_l33;
    gm_tcfa6l7reoosn gm_l34;
    gm_tkn42u7na3t81 gm_l35;
    {
        gm_ts6oqppjh0ba3 t32 = gm_l2;
        uint8_t t33 = gm_f_is_cmp_r2i4hv9(t32);
        if (t33) {
            {
                void * t34 = gm_l0;
                gm_tl874t2atnlh3 t35 = gm_l1;
                gm_ts6oqppjh0ba3 t36 = gm_l2;
                gm_t88rcucg1b7uk t37 = gm_l3;
                gm_b16_8 t38 = gm_l6;
                gm_b16_8 t39 = gm_l7;
                gm_f_cmp_op_mflafbf((void *)&gm_l27, (void *)NULL, cx, NULL, t34, t35, t36, t37, t38, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t40 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
            if (t40) {
            } else {
                gm_t76123gfet73g t41 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l27) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t41);
                goto gm_fdone;
            }
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 8));
            gm_l9 = t42;
            void * t43 = GM_LD(void *, ((uint8_t *)&gm_l8));
            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t44, gm_srcj10g653a00lt, 36, 9);
            uint8_t t45 = gm_l9;
            if (t45) {
                gm_l28 = ((uint8_t)1ULL);
            } else {
                gm_l28 = ((uint8_t)0ULL);
            }
            uint8_t t46 = gm_l28;
            GM_ST(uint8_t, (((uint8_t *)t43) + (uintptr_t)((uint64_t)0ULL) * 1), t46);
            {
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
        }
        void * t47 = gm_l0;
        gm_t88rcucg1b7uk t48 = gm_l3;
        gm_f_kind_htv6093((void *)&gm_l30, t47, GM_CONV(gm_csguankko4lmhd, t48));
        {
            {
                {
                    {
                        {
                            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                            uint8_t t50 = (uint8_t)(t49 == ((uint8_t)0ULL));
                            if (!t50) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)1ULL));
                            if (!t52) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)2ULL));
                            if (!t54) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t55 = gm_l0;
                    gm_tl874t2atnlh3 t56 = gm_l1;
                    gm_ts6oqppjh0ba3 t57 = gm_l2;
                    gm_t88rcucg1b7uk t58 = gm_l3;
                    gm_t88rcucg1b7uk t59 = gm_l4;
                    gm_t88rcucg1b7uk t60 = gm_l5;
                    gm_b16_8 t61 = gm_l6;
                    gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
                    gm_b16_8 t63 = gm_l7;
                    gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
                    gm_b16_8 t65 = gm_l8;
                    gm_f_int_binop_qrbogd9((void *)&gm_l29, (void *)NULL, cx, NULL, t55, t56, t57, t58, t59, t60, t62, t64, t65);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                    uint8_t t67 = (uint8_t)(t66 == ((uint8_t)3ULL));
                    if (!t67) {
                        goto gm_lb7;
                    }
                    void * t68 = gm_l0;
                    gm_t88rcucg1b7uk t69 = gm_l3;
                    gm_b16_8 t70 = gm_l6;
                    gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
                    double t72 = gm_f_get_float_grmhlm4(t68, GM_CONV(gm_csguankko4lmhd, t69), t71);
                    gm_l10 = t72;
                    void * t73 = gm_l0;
                    gm_t88rcucg1b7uk t74 = gm_l3;
                    gm_b16_8 t75 = gm_l7;
                    gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                    double t77 = gm_f_get_float_grmhlm4(t73, GM_CONV(gm_csguankko4lmhd, t74), t76);
                    gm_l11 = t77;
                    {
                        {
                            uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t79 = (uint8_t)(t78 == ((uint8_t)0ULL));
                            if (!t79) {
                                goto gm_lb9;
                            }
                            double t80 = gm_l10;
                            double t81 = gm_l11;
                            double t82 = (t80 + t81);
                            gm_l12 = t82;
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t84 = (uint8_t)(t83 == ((uint8_t)1ULL));
                            if (!t84) {
                                goto gm_lb10;
                            }
                            double t85 = gm_l10;
                            double t86 = gm_l11;
                            double t87 = (t85 - t86);
                            gm_l12 = t87;
                            goto gm_lb8;
                        }
gm_lb10:;
                        {
                            uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)2ULL));
                            if (!t89) {
                                goto gm_lb11;
                            }
                            double t90 = gm_l10;
                            double t91 = gm_l11;
                            double t92 = (t90 * t91);
                            gm_l12 = t92;
                            goto gm_lb8;
                        }
gm_lb11:;
                        {
                            uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t94 = (uint8_t)(t93 == ((uint8_t)4ULL));
                            if (!t94) {
                                goto gm_lb12;
                            }
                            double t95 = gm_l10;
                            double t96 = gm_l11;
                            double t97 = (t95 / t96);
                            gm_l12 = t97;
                            goto gm_lb8;
                        }
gm_lb12:;
                        {
                            void * t98 = gm_l0;
                            gm_tl874t2atnlh3 t99 = gm_l1;
                            gm_ts6oqppjh0ba3 t100 = gm_l2;
                            gm_b16_8 t101 = gm_f_op_sym_6olbepb(t100);
                            gm_tnpifv20irnph t102;
                            GM_ST(gm_b16_8, ((uint8_t *)&t102 + 0), t101);
                            gm_b16_8 t103 = gm_f_format_aib5qn5((void *)NULL, cx, NULL, t102);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&t103));
                            gm_t76123gfet73g t105;
                            gm_f_trap_qh84l9d((void *)&t105, (void *)NULL, cx, NULL, t98, t99, t104);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t105);
                            goto gm_fdone;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 44, 18);
                    }
gm_lb8:;
                    void * t106 = gm_l0;
                    gm_t88rcucg1b7uk t107 = gm_l3;
                    double t108 = gm_l12;
                    gm_b16_8 t109 = gm_l8;
                    gm_f_put_float_fiad72d(t106, GM_CONV(gm_csguankko4lmhd, t107), t108, t109);
                    GM_ST(uint8_t, (uint8_t *)&gm_l29 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l29 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l29 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l29 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l29 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l29 + 24, 0);
                    ((uint8_t *)&gm_l29)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l29 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)11ULL));
                    if (!t111) {
                        goto gm_lb14;
                    }
                    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                    gm_l13 = t112;
                    gm_t88rcucg1b7uk t113 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l30) + 8) + 8));
                    gm_l14 = t113;
                    void * t114 = gm_l0;
                    gm_t88rcucg1b7uk t115 = gm_l14;
                    uint64_t t116 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t114, t115);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t117 = gm_f_us_cuv01fp(t116);
                    gm_l15 = t117;
                    {
                        void * t118 = gm_l0;
                        gm_t88rcucg1b7uk t119 = gm_l4;
                        gm_f_kind_htv6093((void *)&gm_l31, t118, GM_CONV(gm_csguankko4lmhd, t119));
                    }
                    {
                        {
                            uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&gm_l31) + 0));
                            uint8_t t121 = (uint8_t)(t120 == ((uint8_t)11ULL));
                            if (!t121) {
                                goto gm_lb16;
                            }
                            gm_l16 = ((uint8_t)0);
                            goto gm_lb15;
                        }
gm_lb16:;
                        {
                            gm_l16 = ((uint8_t)1);
                            goto gm_lb15;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 56, 25);
                    }
gm_lb15:;
                    {
                        {
                            uint8_t t122 = gm_l16;
                            uint8_t t123 = (uint8_t)!t122;
                            if (!t123) {
                                goto gm_lb19;
                            }
                            {
                                void * t124 = gm_l0;
                                gm_t88rcucg1b7uk t125 = gm_l14;
                                gm_f_kind_htv6093((void *)&gm_l32, t124, GM_CONV(gm_csguankko4lmhd, t125));
                            }
                            uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 0));
                            uint8_t t127 = (uint8_t)(t126 == ((uint8_t)3ULL));
                            if (!t127) {
                                goto gm_lb19;
                            }
                            uint16_t t128 = GM_LD(uint16_t, (((uint8_t *)&gm_l32) + 8));
                            gm_l17 = t128;
                            uint16_t t129 = gm_l17;
                            uint8_t t130 = (!(t129 == ((uint16_t)16ULL)));
                            if (!t130) {
                                goto gm_lb19;
                            }
                            void * t131 = gm_l0;
                            gm_ts6oqppjh0ba3 t132 = gm_l2;
                            uint16_t t133 = gm_l17;
                            uint64_t t134 = gm_l13;
                            uint64_t t135 = gm_f_us_cuv01fp(t134);
                            gm_b16_8 t136 = gm_l6;
                            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&t136));
                            gm_b16_8 t138 = gm_l7;
                            gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&t138));
                            gm_b16_8 t140 = gm_l8;
                            uint8_t t141 = gm_f_float_lanes_jiq4jkd(t131, t132, t133, t135, t137, t139, t140);
                            if (!t141) {
                                goto gm_lb19;
                            }
                            {
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                        }
gm_lb19:;
                    }
gm_lb18:;
                    uint8_t t142 = gm_l16;
                    if (t142) {
                        gm_t88rcucg1b7uk t143 = gm_l4;
                        gm_l18 = t143;
                    } else {
                        gm_t88rcucg1b7uk t144 = gm_l14;
                        gm_l18 = t144;
                    }
                    {
                        void * t145 = gm_l0;
                        gm_t88rcucg1b7uk t146 = gm_l14;
                        gm_tlehlk3mrhb8h t147;
                        gm_f_kind_htv6093((void *)&t147, t145, GM_CONV(gm_csguankko4lmhd, t146));
                        uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&t147) + 0));
                        uint8_t t149 = (uint8_t)((t148 == ((uint8_t)4ULL)));
                        gm_tlehlk3mrhb8h t150;
                        memset(&t150, 0, sizeof t150);
                        GM_ST(uint8_t, ((uint8_t *)&t150 + 0), ((uint8_t)4ULL));
                        gm_l19 = t149;
                    }
                    gm_l21 = ((uint64_t)0ULL);
                    uint64_t t151 = gm_l13;
                    uint64_t t152 = gm_f_us_cuv01fp(t151);
                    gm_l20 = t152;
                    {
                        for (;;) {
                            uint64_t t153 = gm_l21;
                            uint64_t t154 = gm_l20;
                            uint8_t t155 = (t153 < t154);
                            if (!t155) {
                                goto gm_lb20;
                            }
                            {
                                {
                                    {
                                        uint64_t t156 = gm_l21;
                                        gm_l22 = t156;
                                        void * t157 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t159 = gm_l22;
                                        uint64_t t160 = gm_l15;
                                        uint64_t r161; bool o162 = __builtin_mul_overflow(t159, t160, &r161);
                                        if (o162) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 61, 25);
                                        uint64_t t163 = r161;
                                        uint64_t t164 = gm_l22;
                                        uint64_t r165; bool o166 = __builtin_add_overflow(t164, ((uint64_t)1ULL), &r165);
                                        if (o166) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 61, 35);
                                        uint64_t t167 = r165;
                                        uint64_t t168 = gm_l15;
                                        uint64_t r169; bool o170 = __builtin_mul_overflow(t167, t168, &r169);
                                        if (o170) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 61, 34);
                                        uint64_t t171 = r169;
                                        uint64_t t172 = (uintptr_t)t163;
                                        uint64_t t173 = (uintptr_t)t171;
                                        if (t172 > t173 || t173 > (uintptr_t)t158) gm_trap_slice(t172, t173, t158, gm_srcj10g653a00lt, 61, 23);
                                        uint64_t t174 = ((uintptr_t)t171) - (uintptr_t)t163;
                                        gm_b16_8 t175;
                                        GM_ST(void *, (uint8_t *)&t175, (void *)(((uint8_t *)t157 + (uintptr_t)t163 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(t174));
                                        gm_l23 = t175;
                                        uint8_t t176 = gm_l16;
                                        if (t176) {
                                            gm_b16_8 t177 = gm_l7;
                                            gm_l24 = t177;
                                        } else {
                                            void * t178 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                            uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                            uint64_t t180 = gm_l22;
                                            uint64_t t181 = gm_l15;
                                            uint64_t r182; bool o183 = __builtin_mul_overflow(t180, t181, &r182);
                                            if (o183) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 62, 47);
                                            uint64_t t184 = r182;
                                            uint64_t t185 = gm_l22;
                                            uint64_t r186; bool o187 = __builtin_add_overflow(t185, ((uint64_t)1ULL), &r186);
                                            if (o187) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 62, 57);
                                            uint64_t t188 = r186;
                                            uint64_t t189 = gm_l15;
                                            uint64_t r190; bool o191 = __builtin_mul_overflow(t188, t189, &r190);
                                            if (o191) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 62, 56);
                                            uint64_t t192 = r190;
                                            uint64_t t193 = (uintptr_t)t184;
                                            uint64_t t194 = (uintptr_t)t192;
                                            if (t193 > t194 || t194 > (uintptr_t)t179) gm_trap_slice(t193, t194, t179, gm_srcj10g653a00lt, 62, 45);
                                            uint64_t t195 = ((uintptr_t)t192) - (uintptr_t)t184;
                                            gm_b16_8 t196;
                                            GM_ST(void *, (uint8_t *)&t196, (void *)(((uint8_t *)t178 + (uintptr_t)t184 * 1)));
                                            GM_ST(uintptr_t, (uint8_t *)&t196 + 8, (uintptr_t)(t195));
                                            gm_l24 = t196;
                                        }
                                        void * t197 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                        uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        uint64_t t199 = gm_l22;
                                        uint64_t t200 = gm_l15;
                                        uint64_t r201; bool o202 = __builtin_mul_overflow(t199, t200, &r201);
                                        if (o202) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 63, 27);
                                        uint64_t t203 = r201;
                                        uint64_t t204 = gm_l22;
                                        uint64_t r205; bool o206 = __builtin_add_overflow(t204, ((uint64_t)1ULL), &r205);
                                        if (o206) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 63, 37);
                                        uint64_t t207 = r205;
                                        uint64_t t208 = gm_l15;
                                        uint64_t r209; bool o210 = __builtin_mul_overflow(t207, t208, &r209);
                                        if (o210) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 63, 36);
                                        uint64_t t211 = r209;
                                        uint64_t t212 = (uintptr_t)t203;
                                        uint64_t t213 = (uintptr_t)t211;
                                        if (t212 > t213 || t213 > (uintptr_t)t198) gm_trap_slice(t212, t213, t198, gm_srcj10g653a00lt, 63, 23);
                                        uint64_t t214 = ((uintptr_t)t211) - (uintptr_t)t203;
                                        gm_b16_8 t215;
                                        GM_ST(void *, (uint8_t *)&t215, (void *)(((uint8_t *)t197 + (uintptr_t)t203 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t215 + 8, (uintptr_t)(t214));
                                        gm_l25 = t215;
                                        uint8_t t216 = gm_l19;
                                        if (t216) {
                                            void * t217 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                            uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t218)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t218, gm_srcj10g653a00lt, 66, 21);
                                            {
                                                {
                                                    uint8_t t219 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                    uint8_t t220 = (uint8_t)(t219 == ((uint8_t)7ULL));
                                                    if (!t220) {
                                                        goto gm_lb26;
                                                    }
                                                    void * t221 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                    uint64_t t222 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t222)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t222, gm_srcj10g653a00lt, 67, 36);
                                                    uint8_t t223 = GM_LD(uint8_t, (((uint8_t *)t221) + (uintptr_t)((uint64_t)0ULL) * 1));
                                                    void * t224 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                                    uint64_t t225 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t225)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t225, gm_srcj10g653a00lt, 67, 44);
                                                    uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)t224) + (uintptr_t)((uint64_t)0ULL) * 1));
                                                    uint8_t t227 = (uint8_t)(t223 & t226);
                                                    gm_l33 = t227;
                                                    goto gm_lb25;
                                                }
gm_lb26:;
                                                {
                                                    uint8_t t228 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                    uint8_t t229 = (uint8_t)(t228 == ((uint8_t)8ULL));
                                                    if (!t229) {
                                                        goto gm_lb27;
                                                    }
                                                    void * t230 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                    uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t231)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t231, gm_srcj10g653a00lt, 68, 35);
                                                    uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)t230) + (uintptr_t)((uint64_t)0ULL) * 1));
                                                    void * t233 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                                    uint64_t t234 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t234)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t234, gm_srcj10g653a00lt, 68, 43);
                                                    uint8_t t235 = GM_LD(uint8_t, (((uint8_t *)t233) + (uintptr_t)((uint64_t)0ULL) * 1));
                                                    uint8_t t236 = (uint8_t)(t232 | t235);
                                                    gm_l33 = t236;
                                                    goto gm_lb25;
                                                }
gm_lb27:;
                                                {
                                                    void * t237 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                    uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t238)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t238, gm_srcj10g653a00lt, 69, 30);
                                                    uint8_t t239 = GM_LD(uint8_t, (((uint8_t *)t237) + (uintptr_t)((uint64_t)0ULL) * 1));
                                                    void * t240 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                                    uint64_t t241 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t241)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t241, gm_srcj10g653a00lt, 69, 38);
                                                    uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)t240) + (uintptr_t)((uint64_t)0ULL) * 1));
                                                    uint8_t t243 = (uint8_t)(t239 ^ t242);
                                                    gm_l33 = t243;
                                                    goto gm_lb25;
                                                }
gm_lb28:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 66, 29);
                                            }
gm_lb25:;
                                            uint8_t t244 = gm_l33;
                                            GM_ST(uint8_t, (((uint8_t *)t217) + (uintptr_t)((uint64_t)0ULL) * 1), t244);
                                        } else {
                                            void * t245 = gm_l0;
                                            gm_tl874t2atnlh3 t246 = gm_l1;
                                            gm_ts6oqppjh0ba3 t247 = gm_l2;
                                            gm_t88rcucg1b7uk t248 = gm_l14;
                                            gm_t88rcucg1b7uk t249 = gm_l18;
                                            gm_t88rcucg1b7uk t250 = gm_l14;
                                            gm_b16_8 t251 = gm_l23;
                                            gm_b16_8 t252 = gm_l24;
                                            gm_b16_8 t253 = gm_l25;
                                            gm_f_binop_nrsq3mp((void *)&gm_l34, (void *)NULL, cx, NULL, t245, t246, t247, t248, t249, t250, t251, t252, t253);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t254 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
                                            if (t254) {
                                            } else {
                                                gm_t76123gfet73g t255 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l34) + 8));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t255);
                                                goto gm_fdone;
                                            }
                                        }
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 60, 13);
                                }
gm_lb23:;
                            }
gm_lb22:;
                            uint64_t t256 = gm_l21;
                            uint64_t t257 = (uint64_t)((uint64_t)t256 + (uint64_t)((uint64_t)1ULL));
                            gm_l21 = t257;
                        }
                    }
gm_lb20:;
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l29 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l29 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l29 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l29 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l29 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l29 + 24, 0);
                        ((uint8_t *)&gm_l29)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l29 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t258 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                    uint8_t t259 = (uint8_t)(t258 == ((uint8_t)17ULL));
                    if (!t259) {
                        goto gm_lb29;
                    }
                    void * t260 = gm_l0;
                    gm_t88rcucg1b7uk t261 = gm_l3;
                    gm_tkn42u7na3t81 t262 = gm_f_bits_struct_ty_22ue20s(t260, GM_CONV(gm_csguankko4lmhd, t261));
                    gm_l35 = t262;
                    uint8_t t263 = (uint8_t)((((uint8_t *)&gm_l35))[4] != 0);
                    if (t263) {
                        gm_t88rcucg1b7uk t264 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l35));
                        gm_l26 = t264;
                    } else {
                        void * t265 = gm_l0;
                        gm_tl874t2atnlh3 t266 = gm_l1;
                        gm_ts6oqppjh0ba3 t267 = gm_l2;
                        gm_b16_8 t268 = gm_f_op_sym_6olbepb(t267);
                        void * t269 = gm_l0;
                        void * t270 = GM_LD(void *, (((uint8_t *)t269) + 8));
                        gm_t88rcucg1b7uk t271 = gm_l3;
                        gm_b16_8 t272 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t270, t271);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t273;
                        GM_ST(gm_b16_8, ((uint8_t *)&t273 + 0), t268);
                        GM_ST(gm_b16_8, ((uint8_t *)&t273 + 16), t272);
                        gm_b16_8 t274 = gm_f_format_bvot0a7((void *)NULL, cx, NULL, &t273);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t275 = GM_LD(gm_b16_8, ((uint8_t *)&t274));
                        gm_t76123gfet73g t276;
                        gm_f_trap_qh84l9d((void *)&t276, (void *)NULL, cx, NULL, t265, t266, t275);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t276);
                        goto gm_fdone;
                    }
                    void * t277 = gm_l0;
                    gm_tl874t2atnlh3 t278 = gm_l1;
                    gm_ts6oqppjh0ba3 t279 = gm_l2;
                    gm_t88rcucg1b7uk t280 = gm_l26;
                    gm_t88rcucg1b7uk t281 = gm_l26;
                    gm_t88rcucg1b7uk t282 = gm_l26;
                    gm_b16_8 t283 = gm_l6;
                    gm_b16_8 t284 = GM_LD(gm_b16_8, ((uint8_t *)&t283));
                    gm_b16_8 t285 = gm_l7;
                    gm_b16_8 t286 = GM_LD(gm_b16_8, ((uint8_t *)&t285));
                    gm_b16_8 t287 = gm_l8;
                    gm_f_int_binop_qrbogd9((void *)&gm_l29, (void *)NULL, cx, NULL, t277, t278, t279, t280, t281, t282, t284, t286, t287);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb29:;
                {
                    {
                        void * t288 = gm_l0;
                        gm_tl874t2atnlh3 t289 = gm_l1;
                        gm_ts6oqppjh0ba3 t290 = gm_l2;
                        gm_b16_8 t291 = gm_f_op_sym_6olbepb(t290);
                        void * t292 = gm_l0;
                        void * t293 = GM_LD(void *, (((uint8_t *)t292) + 8));
                        gm_t88rcucg1b7uk t294 = gm_l3;
                        gm_b16_8 t295 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t293, t294);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t296;
                        GM_ST(gm_b16_8, ((uint8_t *)&t296 + 0), t291);
                        GM_ST(gm_b16_8, ((uint8_t *)&t296 + 16), t295);
                        gm_b16_8 t297 = gm_f_format_bvot0a7((void *)NULL, cx, NULL, &t296);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t298 = GM_LD(gm_b16_8, ((uint8_t *)&t297));
                        gm_t76123gfet73g t299;
                        gm_f_trap_qh84l9d((void *)&t299, (void *)NULL, cx, NULL, t288, t289, t298);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l29 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l29 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l29 + 4, 0);
                        ((uint8_t *)&gm_l29)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l29 + 8), t299);
                    }
                    goto gm_lb1;
                }
gm_lb30:;
                gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 39, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l29), 32);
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
inline __attribute__((aligned(4))) uint8_t gm_f_bytes_equal_cksjlgj(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bytes_equal_cksjlgj F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 301u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t14 = (!(t12 == t13));
    if (t14) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l2 = t15;
    {
        {
            uint64_t t16 = gm_l3;
            uint64_t t17 = gm_l2;
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb6;
            }
            uint64_t t19 = (uint64_t)((uint64_t)t17 - (uint64_t)((uint64_t)1ULL));
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb6;
            }
            for (;;) {
                uint64_t t22 = gm_l3;
                uint64_t t23 = gm_l2;
                uint8_t t24 = (t22 < t23);
                if (!t24) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t25 = gm_l3;
                            gm_l4 = t25;
                            void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t28 = gm_l4;
                            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)t28 * 1));
                            void * t30 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t32 = gm_l4;
                            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t32 * 1));
                            uint8_t t34 = (!(t29 == t33));
                            if (t34) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            goto gm_lb8;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 381, 5);
                    }
gm_lb8:;
                }
gm_lb7:;
                uint64_t t35 = gm_l3;
                uint64_t t36 = (uint64_t)((uint64_t)t35 + (uint64_t)((uint64_t)1ULL));
                gm_l3 = t36;
            }
        }
gm_lb6:;
        for (;;) {
            uint64_t t37 = gm_l3;
            uint64_t t38 = gm_l2;
            uint8_t t39 = (t37 < t38);
            if (!t39) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t40 = gm_l3;
                        gm_l4 = t40;
                        void * t41 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t43 = gm_l4;
                        uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)t41) + (uintptr_t)t43 * 1));
                        void * t45 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t47 = gm_l4;
                        if ((uintptr_t)t47 >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)t47, t46, gm_srcj10g653a00lt, 382, 24);
                        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)t45) + (uintptr_t)t47 * 1));
                        uint8_t t49 = (!(t44 == t48));
                        if (t49) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 381, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t50 = gm_l3;
            uint64_t t51 = (uint64_t)((uint64_t)t50 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t51;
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
__attribute__((aligned(4))) void gm_f_cmp_op_mflafbf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_ts6oqppjh0ba3 a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_b16_8 a5) {
    struct gm_fr_cmp_op_mflafbf F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_ts6oqppjh0ba3 gm_l2; /* op */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_b16_8 gm_l4; /* x */
    gm_b16_8 gm_l5; /* y */
    gm_ttovhfee8mf28 gm_l6; /* info */
    unsigned __int128 gm_l7; /* a */
    unsigned __int128 gm_l8; /* c */
    __int128 gm_l9; /* p */
    __int128 gm_l10; /* q */
    GM_STACK_CHECK(&F, 1224u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tg5lql6itufk7 gm_l11;
    gm_t1ec8br9ddkav gm_l12;
    gm_t1ec8br9ddkav gm_l13;
    gm_t1ec8br9ddkav gm_l14;
    gm_t1ec8br9ddkav gm_l15;
    gm_t1ec8br9ddkav gm_l16;
    {
        {
            void * t19 = gm_l0;
            gm_t88rcucg1b7uk t20 = gm_l3;
            gm_tg5lql6itufk7 t21 = gm_f_int_info_ulcevdv(t19, GM_CONV(gm_csguankko4lmhd, t20));
            gm_l11 = t21;
            uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
            if (!t22) {
                goto gm_lb2;
            }
            gm_ttovhfee8mf28 t23 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l11));
            gm_l6 = t23;
            uint8_t t24 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
            uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 4));
            void * t26 = gm_l0;
            gm_b16_8 t27 = gm_l4;
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
            unsigned __int128 t29 = gm_f_get_uint_bq8c4b7(t26, t28);
            unsigned __int128 t30 = gm_f_num_ext_348kmbu(t24, t25, t29);
            gm_l7 = t30;
            uint8_t t31 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
            uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 4));
            void * t33 = gm_l0;
            gm_b16_8 t34 = gm_l5;
            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
            unsigned __int128 t36 = gm_f_get_uint_bq8c4b7(t33, t35);
            unsigned __int128 t37 = gm_f_num_ext_348kmbu(t31, t32, t36);
            gm_l8 = t37;
            uint8_t t38 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
            if (t38) {
                unsigned __int128 t39 = gm_l7;
                __int128 t40;
                memset(&t40, 0, sizeof t40); memcpy(&t40, ((uint8_t *)&t39), sizeof t40 < 16 ? sizeof t40 : 16);
                gm_l9 = t40;
                unsigned __int128 t41 = gm_l8;
                __int128 t42;
                memset(&t42, 0, sizeof t42); memcpy(&t42, ((uint8_t *)&t41), sizeof t42 < 16 ? sizeof t42 : 16);
                gm_l10 = t42;
                {
                    {
                        uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t44 = (uint8_t)(t43 == ((uint8_t)10ULL));
                        if (!t44) {
                            goto gm_lb4;
                        }
                        __int128 t45 = gm_l9;
                        __int128 t46 = gm_l10;
                        uint8_t t47 = (t45 < t46);
                        GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&gm_l12 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l12 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l12 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l12 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l12 + 24, 0);
                        ((uint8_t *)&gm_l12)[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 8), t47);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t49 = (uint8_t)(t48 == ((uint8_t)11ULL));
                        if (!t49) {
                            goto gm_lb5;
                        }
                        __int128 t50 = gm_l9;
                        __int128 t51 = gm_l10;
                        uint8_t t52 = (t50 <= t51);
                        GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&gm_l12 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l12 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l12 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l12 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l12 + 24, 0);
                        ((uint8_t *)&gm_l12)[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 8), t52);
                        goto gm_lb3;
                    }
gm_lb5:;
                    {
                        uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                        uint8_t t54 = (uint8_t)(t53 == ((uint8_t)12ULL));
                        if (!t54) {
                            goto gm_lb6;
                        }
                        __int128 t55 = gm_l9;
                        __int128 t56 = gm_l10;
                        uint8_t t57 = (t55 > t56);
                        GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&gm_l12 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l12 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l12 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l12 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l12 + 24, 0);
                        ((uint8_t *)&gm_l12)[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 8), t57);
                        goto gm_lb3;
                    }
gm_lb6:;
                    {
                        __int128 t58 = gm_l9;
                        __int128 t59 = gm_l10;
                        uint8_t t60 = (t58 >= t59);
                        GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&gm_l12 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l12 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l12 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l12 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l12 + 24, 0);
                        ((uint8_t *)&gm_l12)[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 8), t60);
                        goto gm_lb3;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 192, 20);
                }
gm_lb3:;
                memmove(gm_out, ((uint8_t *)&gm_l12), 32);
                goto gm_fdone;
            }
            {
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)10ULL));
                    if (!t62) {
                        goto gm_lb9;
                    }
                    unsigned __int128 t63 = gm_l7;
                    unsigned __int128 t64 = gm_l8;
                    uint8_t t65 = (t63 < t64);
                    GM_ST(uint8_t, (uint8_t *)&gm_l13 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l13 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l13 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l13 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l13 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l13 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l13 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l13 + 24, 0);
                    ((uint8_t *)&gm_l13)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l13 + 8), t65);
                    goto gm_lb8;
                }
gm_lb9:;
                {
                    uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t67 = (uint8_t)(t66 == ((uint8_t)11ULL));
                    if (!t67) {
                        goto gm_lb10;
                    }
                    unsigned __int128 t68 = gm_l7;
                    unsigned __int128 t69 = gm_l8;
                    uint8_t t70 = (t68 <= t69);
                    GM_ST(uint8_t, (uint8_t *)&gm_l13 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l13 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l13 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l13 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l13 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l13 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l13 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l13 + 24, 0);
                    ((uint8_t *)&gm_l13)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l13 + 8), t70);
                    goto gm_lb8;
                }
gm_lb10:;
                {
                    uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t72 = (uint8_t)(t71 == ((uint8_t)12ULL));
                    if (!t72) {
                        goto gm_lb11;
                    }
                    unsigned __int128 t73 = gm_l7;
                    unsigned __int128 t74 = gm_l8;
                    uint8_t t75 = (t73 > t74);
                    GM_ST(uint8_t, (uint8_t *)&gm_l13 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l13 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l13 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l13 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l13 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l13 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l13 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l13 + 24, 0);
                    ((uint8_t *)&gm_l13)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l13 + 8), t75);
                    goto gm_lb8;
                }
gm_lb11:;
                {
                    unsigned __int128 t76 = gm_l7;
                    unsigned __int128 t77 = gm_l8;
                    uint8_t t78 = (t76 >= t77);
                    GM_ST(uint8_t, (uint8_t *)&gm_l13 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l13 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l13 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l13 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l13 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l13 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l13 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l13 + 24, 0);
                    ((uint8_t *)&gm_l13)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l13 + 8), t78);
                    goto gm_lb8;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 199, 16);
            }
gm_lb8:;
            memmove(gm_out, ((uint8_t *)&gm_l13), 32);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t80 = (uint8_t)(t79 == ((uint8_t)10ULL));
            if (!t80) {
                goto gm_lb14;
            }
            void * t81 = gm_l0;
            gm_tl874t2atnlh3 t82 = gm_l1;
            gm_t88rcucg1b7uk t83 = gm_l3;
            gm_b16_8 t84 = gm_l4;
            gm_b16_8 t85 = gm_l5;
            gm_f_less_nbfe87l((void *)&gm_l14, (void *)NULL, cx, NULL, t81, t82, t83, t84, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb13;
        }
gm_lb14:;
        {
            uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t87 = (uint8_t)(t86 == ((uint8_t)12ULL));
            if (!t87) {
                goto gm_lb15;
            }
            void * t88 = gm_l0;
            gm_tl874t2atnlh3 t89 = gm_l1;
            gm_t88rcucg1b7uk t90 = gm_l3;
            gm_b16_8 t91 = gm_l5;
            gm_b16_8 t92 = gm_l4;
            gm_f_less_nbfe87l((void *)&gm_l14, (void *)NULL, cx, NULL, t88, t89, t90, t91, t92);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb13;
        }
gm_lb15:;
        {
            uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t94 = (uint8_t)(t93 == ((uint8_t)11ULL));
            if (!t94) {
                goto gm_lb16;
            }
            {
                void * t95 = gm_l0;
                gm_tl874t2atnlh3 t96 = gm_l1;
                gm_t88rcucg1b7uk t97 = gm_l3;
                gm_b16_8 t98 = gm_l4;
                gm_b16_8 t99 = gm_l5;
                gm_f_less_nbfe87l((void *)&gm_l15, (void *)NULL, cx, NULL, t95, t96, t97, t98, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t100 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
            if (t100) {
            } else {
                gm_t76123gfet73g t101 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l15) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t101);
                goto gm_fdone;
            }
            uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 8));
            if (t102) {
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)1));
                goto gm_fdone;
            }
            {
                void * t103 = gm_l0;
                gm_tl874t2atnlh3 t104 = gm_l1;
                gm_t88rcucg1b7uk t105 = gm_l3;
                gm_b16_8 t106 = gm_l4;
                gm_b16_8 t107 = gm_l5;
                gm_f_equal_e5vf82h((void *)&gm_l14, (void *)NULL, cx, NULL, t103, t104, t105, t106, t107);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb13;
        }
gm_lb16:;
        {
            {
                void * t108 = gm_l0;
                gm_tl874t2atnlh3 t109 = gm_l1;
                gm_t88rcucg1b7uk t110 = gm_l3;
                gm_b16_8 t111 = gm_l5;
                gm_b16_8 t112 = gm_l4;
                gm_f_less_nbfe87l((void *)&gm_l16, (void *)NULL, cx, NULL, t108, t109, t110, t111, t112);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t113 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
            if (t113) {
            } else {
                gm_t76123gfet73g t114 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l16) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t114);
                goto gm_fdone;
            }
            uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 8));
            if (t115) {
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)1));
                goto gm_fdone;
            }
            {
                void * t116 = gm_l0;
                gm_tl874t2atnlh3 t117 = gm_l1;
                gm_t88rcucg1b7uk t118 = gm_l3;
                gm_b16_8 t119 = gm_l5;
                gm_b16_8 t120 = gm_l4;
                gm_f_equal_e5vf82h((void *)&gm_l14, (void *)NULL, cx, NULL, t116, t117, t118, t119, t120);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb13;
        }
gm_lb17:;
        gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 206, 5);
    }
gm_lb13:;
    memmove(gm_out, ((uint8_t *)&gm_l14), 32);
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
__attribute__((aligned(4))) void gm_f_contains_nugmipn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5) {
    struct gm_fr_contains_nugmipn F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* _elem_ty */
    gm_b16_8 gm_l3; /* x */
    gm_t88rcucg1b7uk gm_l4; /* cty */
    gm_b16_8 gm_l5; /* c */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    gm_b16_8 gm_l10; /* elems */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    void * gm_l14; /* a */
    gm_b16_8 gm_l15; /* other */
    uint8_t gm_l16; /* incl */
    gm_tfbnciphf3261 gm_l17; /* lf */
    gm_tfbnciphf3261 gm_l18; /* hf */
    gm_b16_8 gm_l19; /* lo */
    gm_b16_8 gm_l20; /* hi */
    uint8_t gm_l21; /* ge_lo */
    uint8_t gm_l22; /* below */
    GM_STACK_CHECK(&F, 2039u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t1ec8br9ddkav gm_l23;
    gm_tlehlk3mrhb8h gm_l24;
    gm_tmc91gv7n9c0i gm_l25;
    gm_t1ec8br9ddkav gm_l26;
    gm_t1ec8br9ddkav gm_l27;
    void * gm_l28;
    gm_t1ec8br9ddkav gm_l29;
    gm_t1ec8br9ddkav gm_l30;
    gm_t1ec8br9ddkav gm_l31;
    uint8_t gm_l32;
    {
        void * t24 = gm_l0;
        gm_t88rcucg1b7uk t25 = gm_l4;
        gm_f_kind_htv6093((void *)&gm_l24, t24, GM_CONV(gm_csguankko4lmhd, t25));
        {
            {
                {
                    {
                        {
                            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)11ULL));
                            if (!t27) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)10ULL));
                            if (!t29) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    {
                        void * t30 = gm_l0;
                        gm_tl874t2atnlh3 t31 = gm_l1;
                        gm_t88rcucg1b7uk t32 = gm_l4;
                        gm_b16_8 t33 = gm_l5;
                        gm_f_seq_of_ifahtjs((void *)&gm_l25, (void *)NULL, cx, NULL, t30, t31, t32, t33);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t34 = (uint8_t)!((((uint8_t *)&gm_l25))[0] != 0);
                    if (t34) {
                    } else {
                        gm_t76123gfet73g t35 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l25) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t35);
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l25) + 8), 40);
                    }
                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                    uint8_t t37 = ((t36 == ((uint64_t)0ULL)));
                    if (t37) {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)0));
                        goto gm_fdone;
                    }
                    gm_l8 = ((uint64_t)0ULL);
                    uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 24) + 8));
                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                    if (t39 == 0) gm_trap("division by zero", gm_srcj10g653a00lt, 397, 21);
                    uint64_t t40 = (uint64_t)(t38 / t39);
                    gm_l7 = t40;
                    {
                        for (;;) {
                            uint64_t t41 = gm_l8;
                            uint64_t t42 = gm_l7;
                            uint8_t t43 = (t41 < t42);
                            if (!t43) {
                                goto gm_lb6;
                            }
                            {
                                {
                                    {
                                        uint64_t t44 = gm_l8;
                                        gm_l9 = t44;
                                        void * t45 = gm_l0;
                                        gm_tl874t2atnlh3 t46 = gm_l1;
                                        gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l6));
                                        void * t48 = GM_LD(void *, (((uint8_t *)&F.l6) + 24));
                                        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 24) + 8));
                                        uint64_t t50 = gm_l9;
                                        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                        uint64_t r52; bool o53 = __builtin_mul_overflow(t50, t51, &r52);
                                        if (o53) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 398, 49);
                                        uint64_t t54 = r52;
                                        uint64_t t55 = gm_l9;
                                        uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
                                        if (o57) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 398, 61);
                                        uint64_t t58 = r56;
                                        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                        uint64_t r60; bool o61 = __builtin_mul_overflow(t58, t59, &r60);
                                        if (o61) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 398, 60);
                                        uint64_t t62 = r60;
                                        uint64_t t63 = (uintptr_t)t54;
                                        uint64_t t64 = (uintptr_t)t62;
                                        if (t63 > t64 || t64 > (uintptr_t)t49) gm_trap_slice(t63, t64, t49, gm_srcj10g653a00lt, 398, 42);
                                        uint64_t t65 = ((uintptr_t)t62) - (uintptr_t)t54;
                                        gm_b16_8 t66;
                                        GM_ST(void *, (uint8_t *)&t66, (void *)(((uint8_t *)t48 + (uintptr_t)t54 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(t65));
                                        gm_b16_8 t67 = gm_l3;
                                        gm_f_equal_e5vf82h((void *)&gm_l26, (void *)NULL, cx, NULL, t45, t46, t47, t66, t67);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t68 = (uint8_t)!((((uint8_t *)&gm_l26))[0] != 0);
                                        if (t68) {
                                        } else {
                                            gm_t76123gfet73g t69 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l26) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t69);
                                            goto gm_fdone;
                                        }
                                        uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 8));
                                        if (t70) {
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                                            GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)1));
                                            goto gm_fdone;
                                        }
                                        goto gm_lb9;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 397, 9);
                                }
gm_lb9:;
                            }
gm_lb8:;
                            uint64_t t71 = gm_l8;
                            uint64_t t72 = (uint64_t)((uint64_t)t71 + (uint64_t)((uint64_t)1ULL));
                            gm_l8 = t72;
                        }
                    }
gm_lb6:;
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l23 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l23 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l23 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&gm_l23 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l23 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l23 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l23 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l23 + 24, 0);
                        ((uint8_t *)&gm_l23)[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&gm_l23 + 8), ((uint8_t)0));
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)12ULL));
                    if (!t74) {
                        goto gm_lb11;
                    }
                    gm_b16_8 t75 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 8));
                    gm_l10 = t75;
                    gm_l12 = ((uint64_t)0ULL);
                    uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    gm_l11 = t76;
                    {
                        for (;;) {
                            uint64_t t77 = gm_l12;
                            uint64_t t78 = gm_l11;
                            uint8_t t79 = (t77 < t78);
                            if (!t79) {
                                goto gm_lb12;
                            }
                            {
                                {
                                    {
                                        uint64_t t80 = gm_l12;
                                        gm_l13 = t80;
                                        void * t81 = gm_l0;
                                        gm_tl874t2atnlh3 t82 = gm_l1;
                                        void * t83 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                        uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                        uint64_t t85 = gm_l13;
                                        gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t83) + (uintptr_t)t85 * 4));
                                        void * t87 = gm_l0;
                                        gm_t88rcucg1b7uk t88 = gm_l4;
                                        gm_b16_8 t89 = gm_l5;
                                        uint64_t t90 = gm_l13;
                                        if (!((uint64_t)(t90) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj10g653a00lt, 404, 66);
                                        uint32_t t91 = (uint32_t)t90;
                                        gm_b16_8 t92 = gm_f_field_bytes_bhivr4s((void *)NULL, cx, NULL, t87, t88, t89, t91);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t93 = gm_l3;
                                        gm_f_equal_e5vf82h((void *)&gm_l27, (void *)NULL, cx, NULL, t81, t82, t86, t92, t93);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t94 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
                                        if (t94) {
                                        } else {
                                            gm_t76123gfet73g t95 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l27) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t95);
                                            goto gm_fdone;
                                        }
                                        uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 8));
                                        if (t96) {
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                                            GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)1));
                                            goto gm_fdone;
                                        }
                                        goto gm_lb15;
                                    }
gm_lb16:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 403, 9);
                                }
gm_lb15:;
                            }
gm_lb14:;
                            uint64_t t97 = gm_l12;
                            uint64_t t98 = (uint64_t)((uint64_t)t97 + (uint64_t)((uint64_t)1ULL));
                            gm_l12 = t98;
                        }
                    }
gm_lb12:;
                    GM_ST(uint8_t, (uint8_t *)&gm_l23 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l23 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l23 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l23 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l23 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l23 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l23 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l23 + 24, 0);
                    ((uint8_t *)&gm_l23)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l23 + 8), ((uint8_t)0));
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                    uint8_t t100 = (uint8_t)(t99 == ((uint8_t)17ULL));
                    if (!t100) {
                        goto gm_lb17;
                    }
                    void * t101 = gm_l0;
                    gm_t88rcucg1b7uk t102 = gm_l4;
                    void * t103 = gm_f_adt_of_8k5vqud(t101, GM_CONV(gm_csguankko4lmhd, t102));
                    gm_l28 = t103;
                    uint8_t t104 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l28)) != 0);
                    if (t104) {
                        void * t105 = GM_LD(void *, ((uint8_t *)&gm_l28));
                        gm_l14 = t105;
                    } else {
                        void * t106 = gm_l0;
                        gm_tl874t2atnlh3 t107 = gm_l1;
                        gm_b16_8 t108;
                        GM_ST(void *, (uint8_t *)&t108, (void *)(gm_sa2pnk1jujp5p));
                        GM_ST(uintptr_t, (uint8_t *)&t108 + 8, (uintptr_t)(22));
                        gm_t76123gfet73g t109;
                        gm_f_trap_qh84l9d((void *)&t109, (void *)NULL, cx, NULL, t106, t107, t108);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t109);
                        goto gm_fdone;
                    }
                    void * t110 = gm_l14;
                    {
                        {
                            gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)t110));
                            gm_b16_8 t112;
                            GM_ST(void *, (uint8_t *)&t112, (void *)(gm_seue7mq07v0oc));
                            GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(5));
                            uint8_t t113 = (gm_eq0iqiubfm7e(((uint8_t *)&t111), ((uint8_t *)&t112)));
                            if (!t113) {
                                goto gm_lb19;
                            }
                            gm_l16 = ((uint8_t)0);
                            goto gm_lb18;
                        }
gm_lb19:;
                        {
                            gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)t110));
                            gm_b16_8 t115;
                            GM_ST(void *, (uint8_t *)&t115, (void *)(gm_s43cq4krigs2b));
                            GM_ST(uintptr_t, (uint8_t *)&t115 + 8, (uintptr_t)(9));
                            uint8_t t116 = (gm_eq0iqiubfm7e(((uint8_t *)&t114), ((uint8_t *)&t115)));
                            if (!t116) {
                                goto gm_lb20;
                            }
                            gm_l16 = ((uint8_t)1);
                            goto gm_lb18;
                        }
gm_lb20:;
                        {
                            gm_b16_8 t117 = GM_LD(gm_b16_8, ((uint8_t *)t110));
                            gm_l15 = t117;
                            {
                                void * t118 = gm_l0;
                                gm_tl874t2atnlh3 t119 = gm_l1;
                                gm_b16_8 t120 = gm_l15;
                                gm_tnpifv20irnph t121;
                                GM_ST(gm_b16_8, ((uint8_t *)&t121 + 0), t120);
                                gm_b16_8 t122 = gm_f_format_kfcf8tk((void *)NULL, cx, NULL, t121);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t123 = GM_LD(gm_b16_8, ((uint8_t *)&t122));
                                gm_t76123gfet73g t124;
                                gm_f_trap_qh84l9d((void *)&t124, (void *)NULL, cx, NULL, t118, t119, t123);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t124);
                                goto gm_fdone;
                            }
                        }
gm_lb21:;
                        gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 410, 17);
                    }
gm_lb18:;
                    void * t125 = gm_l0;
                    gm_t88rcucg1b7uk t126 = gm_l4;
                    gm_tfbnciphf3261 t127 = gm_f_field_layout_h34salb((void *)NULL, cx, NULL, t125, t126, ((uint32_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l17 = t127;
                    void * t128 = gm_l0;
                    gm_t88rcucg1b7uk t129 = gm_l4;
                    gm_tfbnciphf3261 t130 = gm_f_field_layout_h34salb((void *)NULL, cx, NULL, t128, t129, ((uint32_t)1ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t130;
                    void * t131 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint64_t t134 = gm_f_us_cuv01fp(t133);
                    uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint64_t t136 = gm_f_us_cuv01fp(t135);
                    void * t137 = gm_l0;
                    gm_t88rcucg1b7uk t138 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
                    uint64_t t139 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t137, t138);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t140 = gm_f_us_cuv01fp(t139);
                    uint64_t r141; bool o142 = __builtin_add_overflow(t136, t140, &r141);
                    if (o142) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 417, 29);
                    uint64_t t143 = r141;
                    uint64_t t144 = (uintptr_t)t134;
                    uint64_t t145 = (uintptr_t)t143;
                    if (t144 > t145 || t145 > (uintptr_t)t132) gm_trap_slice(t144, t145, t132, gm_srcj10g653a00lt, 417, 15);
                    uint64_t t146 = ((uintptr_t)t143) - (uintptr_t)t134;
                    gm_b16_8 t147;
                    GM_ST(void *, (uint8_t *)&t147, (void *)(((uint8_t *)t131 + (uintptr_t)t134 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(t146));
                    gm_l19 = t147;
                    void * t148 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint64_t t151 = gm_f_us_cuv01fp(t150);
                    uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint64_t t153 = gm_f_us_cuv01fp(t152);
                    void * t154 = gm_l0;
                    gm_t88rcucg1b7uk t155 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l18));
                    uint64_t t156 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t154, t155);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t157 = gm_f_us_cuv01fp(t156);
                    uint64_t r158; bool o159 = __builtin_add_overflow(t153, t157, &r158);
                    if (o159) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 418, 29);
                    uint64_t t160 = r158;
                    uint64_t t161 = (uintptr_t)t151;
                    uint64_t t162 = (uintptr_t)t160;
                    if (t161 > t162 || t162 > (uintptr_t)t149) gm_trap_slice(t161, t162, t149, gm_srcj10g653a00lt, 418, 15);
                    uint64_t t163 = ((uintptr_t)t160) - (uintptr_t)t151;
                    gm_b16_8 t164;
                    GM_ST(void *, (uint8_t *)&t164, (void *)(((uint8_t *)t148 + (uintptr_t)t151 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t164 + 8, (uintptr_t)(t163));
                    gm_l20 = t164;
                    {
                        void * t165 = gm_l0;
                        gm_tl874t2atnlh3 t166 = gm_l1;
                        gm_t88rcucg1b7uk t167 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
                        gm_b16_8 t168 = gm_l3;
                        gm_b16_8 t169 = gm_l19;
                        gm_f_less_nbfe87l((void *)&gm_l29, (void *)NULL, cx, NULL, t165, t166, t167, t168, t169);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t170 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                    if (t170) {
                    } else {
                        gm_t76123gfet73g t171 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l29) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t171);
                        goto gm_fdone;
                    }
                    uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 8));
                    uint8_t t173 = (uint8_t)!t172;
                    gm_l21 = t173;
                    uint8_t t174 = gm_l16;
                    if (t174) {
                        void * t175 = gm_l0;
                        gm_tl874t2atnlh3 t176 = gm_l1;
                        gm_t88rcucg1b7uk t177 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
                        gm_b16_8 t178 = gm_l20;
                        gm_b16_8 t179 = gm_l3;
                        gm_f_less_nbfe87l((void *)&gm_l30, (void *)NULL, cx, NULL, t175, t176, t177, t178, t179);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t180 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                        if (t180) {
                        } else {
                            gm_t76123gfet73g t181 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l30) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t181);
                            goto gm_fdone;
                        }
                        uint8_t t182 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 8));
                        uint8_t t183 = (uint8_t)!t182;
                        gm_l22 = t183;
                    } else {
                        void * t184 = gm_l0;
                        gm_tl874t2atnlh3 t185 = gm_l1;
                        gm_t88rcucg1b7uk t186 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
                        gm_b16_8 t187 = gm_l3;
                        gm_b16_8 t188 = gm_l20;
                        gm_f_less_nbfe87l((void *)&gm_l31, (void *)NULL, cx, NULL, t184, t185, t186, t187, t188);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t189 = (uint8_t)!((((uint8_t *)&gm_l31))[0] != 0);
                        if (t189) {
                        } else {
                            gm_t76123gfet73g t190 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l31) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t190);
                            goto gm_fdone;
                        }
                        uint8_t t191 = GM_LD(uint8_t, (((uint8_t *)&gm_l31) + 8));
                        gm_l22 = t191;
                    }
                    uint8_t t192 = gm_l21;
                    if (t192) {
                        uint8_t t193 = gm_l22;
                        gm_l32 = t193;
                    } else {
                        gm_l32 = ((uint8_t)0);
                    }
                    {
                        uint8_t t194 = gm_l32;
                        GM_ST(uint8_t, (uint8_t *)&gm_l23 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l23 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l23 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&gm_l23 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l23 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l23 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l23 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l23 + 24, 0);
                        ((uint8_t *)&gm_l23)[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&gm_l23 + 8), t194);
                    }
                    goto gm_lb1;
                }
gm_lb17:;
            }
            {
                {
                    {
                        void * t195 = gm_l0;
                        gm_tl874t2atnlh3 t196 = gm_l1;
                        void * t197 = gm_l0;
                        void * t198 = GM_LD(void *, (((uint8_t *)t197) + 8));
                        gm_t88rcucg1b7uk t199 = gm_l4;
                        gm_b16_8 t200 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t198, t199);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t201;
                        GM_ST(gm_b16_8, ((uint8_t *)&t201 + 0), t200);
                        gm_b16_8 t202 = gm_f_format_kfcf8tk((void *)NULL, cx, NULL, t201);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&t202));
                        gm_t76123gfet73g t204;
                        gm_f_trap_qh84l9d((void *)&t204, (void *)NULL, cx, NULL, t195, t196, t203);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l23 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l23 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l23 + 4, 0);
                        ((uint8_t *)&gm_l23)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l23 + 8), t204);
                    }
                    goto gm_lb1;
                }
gm_lb22:;
                gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 393, 115);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l23), 32);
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
__attribute__((aligned(4))) void gm_f_equal_e5vf82h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_equal_e5vf82h F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* x */
    gm_b16_8 gm_l4; /* y */
    gm_b16_8 gm_l5; /* elems */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* n */
    gm_t88rcucg1b7uk gm_l10; /* elem */
    uint64_t gm_l11; /* esz */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    gm_t88rcucg1b7uk gm_l15; /* elem */
    gm_t2lqu8jsj511d gm_l16; /* pa */
    gm_t2lqu8jsj511d gm_l17; /* pb */
    uint8_t gm_l18; /* is_float */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* i */
    gm_t88rcucg1b7uk gm_l24; /* inner */
    uint8_t gm_l25; /* pa */
    uint8_t gm_l26; /* pb */
    gm_t88rcucg1b7uk gm_l27; /* err */
    gm_t88rcucg1b7uk gm_l28; /* ok */
    uint8_t gm_l29; /* ea */
    gm_t88rcucg1b7uk gm_l30; /* u */
    gm_tcmkompbl09il gm_l31; /* u */
    uint32_t gm_l32; /* va */
    uint32_t gm_l33; /* vb */
    gm_t88rcucg1b7uk gm_l34; /* pt */
    uint64_t gm_l35; /* off */
    uint64_t gm_l36; /* n */
    void * gm_l37; /* a */
    uint64_t gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* i */
    gm_tfbnciphf3261 gm_l42; /* fl */
    uint64_t gm_l43; /* off */
    uint64_t gm_l44; /* n */
    GM_STACK_CHECK(&F, 4655u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t1ec8br9ddkav gm_l45;
    gm_tlehlk3mrhb8h gm_l46;
    gm_t1ec8br9ddkav gm_l47;
    gm_t1ec8br9ddkav gm_l48;
    gm_tlehlk3mrhb8h gm_l49;
    uint8_t gm_l50;
    uint8_t gm_l51;
    gm_tmc91gv7n9c0i gm_l52;
    gm_tmc91gv7n9c0i gm_l53;
    uint8_t gm_l54;
    gm_tlehlk3mrhb8h gm_l55;
    uint8_t gm_l56;
    gm_t1ec8br9ddkav gm_l57;
    gm_t88rcucg1b7uk gm_l58;
    gm_tkn42u7na3t81 gm_l59;
    gm_t57euh612ligr gm_l60;
    gm_t9805qtonbsag gm_l61;
    gm_t9805qtonbsag gm_l62;
    void * gm_l63;
    gm_t1ec8br9ddkav gm_l64;
    gm_t1ec8br9ddkav gm_l65;
    {
        void * t64 = gm_l0;
        gm_t88rcucg1b7uk t65 = gm_l2;
        gm_f_kind_htv6093((void *)&gm_l46, t64, GM_CONV(gm_csguankko4lmhd, t65));
        {
            {
                {
                    {
                        {
                            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                            uint8_t t67 = (uint8_t)(t66 == ((uint8_t)0ULL));
                            if (!t67) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                            uint8_t t69 = (uint8_t)(t68 == ((uint8_t)1ULL));
                            if (!t69) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)2ULL));
                            if (!t71) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t72 = gm_l0;
                    gm_t88rcucg1b7uk t73 = gm_l2;
                    gm_b16_8 t74 = gm_l3;
                    gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
                    unsigned __int128 t76 = gm_f_get_int_pg7p4gc(t72, GM_CONV(gm_csguankko4lmhd, t73), t75);
                    void * t77 = gm_l0;
                    gm_t88rcucg1b7uk t78 = gm_l2;
                    gm_b16_8 t79 = gm_l4;
                    gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                    unsigned __int128 t81 = gm_f_get_int_pg7p4gc(t77, GM_CONV(gm_csguankko4lmhd, t78), t80);
                    uint8_t t82 = ((t76 == t81));
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 24, 0);
                    ((uint8_t *)&gm_l45)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l45 + 8), t82);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t84 = (uint8_t)(t83 == ((uint8_t)3ULL));
                    if (!t84) {
                        goto gm_lb7;
                    }
                    void * t85 = gm_l0;
                    gm_t88rcucg1b7uk t86 = gm_l2;
                    gm_b16_8 t87 = gm_l3;
                    gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&t87));
                    double t89 = gm_f_get_float_grmhlm4(t85, GM_CONV(gm_csguankko4lmhd, t86), t88);
                    void * t90 = gm_l0;
                    gm_t88rcucg1b7uk t91 = gm_l2;
                    gm_b16_8 t92 = gm_l4;
                    gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
                    double t94 = gm_f_get_float_grmhlm4(t90, GM_CONV(gm_csguankko4lmhd, t91), t93);
                    uint8_t t95 = ((t89 == t94));
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 24, 0);
                    ((uint8_t *)&gm_l45)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l45 + 8), t95);
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t97 = (uint8_t)(t96 == ((uint8_t)4ULL));
                    if (!t97) {
                        goto gm_lb8;
                    }
                    void * t98 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t99, gm_srcj10g653a00lt, 295, 15);
                    uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)t98) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t101 = (!(t100 == ((uint8_t)0ULL)));
                    void * t102 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t103, gm_srcj10g653a00lt, 295, 34);
                    uint8_t t104 = GM_LD(uint8_t, (((uint8_t *)t102) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t105 = (!(t104 == ((uint8_t)0ULL)));
                    uint8_t t106 = ((t101 == t105));
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 24, 0);
                    ((uint8_t *)&gm_l45)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l45 + 8), t106);
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    {
                        {
                            uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                            uint8_t t108 = (uint8_t)(t107 == ((uint8_t)8ULL));
                            if (!t108) {
                                goto gm_lb11;
                            }
                            goto gm_lb10;
                        }
gm_lb11:;
                        {
                            uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)9ULL));
                            if (!t110) {
                                goto gm_lb12;
                            }
                            goto gm_lb10;
                        }
gm_lb12:;
                        {
                            uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                            uint8_t t112 = (uint8_t)(t111 == ((uint8_t)7ULL));
                            if (!t112) {
                                goto gm_lb13;
                            }
                            goto gm_lb10;
                        }
gm_lb13:;
                        {
                            uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                            uint8_t t114 = (uint8_t)(t113 == ((uint8_t)16ULL));
                            if (!t114) {
                                goto gm_lb14;
                            }
                            goto gm_lb10;
                        }
gm_lb14:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    void * t115 = gm_l0;
                    gm_b16_8 t116 = gm_l3;
                    gm_b16_8 t117 = GM_LD(gm_b16_8, ((uint8_t *)&t116));
                    uint64_t t118 = gm_f_ptr_of_b77b4c9(t115, t117);
                    void * t119 = gm_l0;
                    gm_b16_8 t120 = gm_l4;
                    gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&t120));
                    uint64_t t122 = gm_f_ptr_of_b77b4c9(t119, t121);
                    uint8_t t123 = ((t118 == t122));
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 24, 0);
                    ((uint8_t *)&gm_l45)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l45 + 8), t123);
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)5ULL));
                    if (!t125) {
                        goto gm_lb15;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 24, 0);
                    ((uint8_t *)&gm_l45)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l45 + 8), ((uint8_t)1));
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t127 = (uint8_t)(t126 == ((uint8_t)12ULL));
                    if (!t127) {
                        goto gm_lb16;
                    }
                    gm_b16_8 t128 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l46) + 8));
                    gm_l5 = t128;
                    gm_l7 = ((uint64_t)0ULL);
                    uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    gm_l6 = t129;
                    {
                        for (;;) {
                            uint64_t t130 = gm_l7;
                            uint64_t t131 = gm_l6;
                            uint8_t t132 = (t130 < t131);
                            if (!t132) {
                                goto gm_lb17;
                            }
                            {
                                {
                                    {
                                        uint64_t t133 = gm_l7;
                                        gm_l8 = t133;
                                        void * t134 = gm_l0;
                                        gm_tl874t2atnlh3 t135 = gm_l1;
                                        void * t136 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                        uint64_t t138 = gm_l8;
                                        gm_t88rcucg1b7uk t139 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t136) + (uintptr_t)t138 * 4));
                                        void * t140 = gm_l0;
                                        gm_t88rcucg1b7uk t141 = gm_l2;
                                        gm_b16_8 t142 = gm_l3;
                                        uint64_t t143 = gm_l8;
                                        if (!((uint64_t)(t143) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj10g653a00lt, 300, 68);
                                        uint32_t t144 = (uint32_t)t143;
                                        gm_b16_8 t145 = gm_f_field_bytes_bhivr4s((void *)NULL, cx, NULL, t140, t141, t142, t144);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t146 = gm_l0;
                                        gm_t88rcucg1b7uk t147 = gm_l2;
                                        gm_b16_8 t148 = gm_l4;
                                        uint64_t t149 = gm_l8;
                                        if (!((uint64_t)(t149) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj10g653a00lt, 300, 100);
                                        uint32_t t150 = (uint32_t)t149;
                                        gm_b16_8 t151 = gm_f_field_bytes_bhivr4s((void *)NULL, cx, NULL, t146, t147, t148, t150);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_f_equal_e5vf82h((void *)&gm_l47, (void *)NULL, cx, NULL, t134, t135, t139, t145, t151);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t152 = (uint8_t)!((((uint8_t *)&gm_l47))[0] != 0);
                                        if (t152) {
                                        } else {
                                            gm_t76123gfet73g t153 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l47) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t153);
                                            goto gm_fdone;
                                        }
                                        uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&gm_l47) + 8));
                                        uint8_t t155 = (uint8_t)!t154;
                                        if (t155) {
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                                            GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)0));
                                            goto gm_fdone;
                                        }
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 299, 9);
                                }
gm_lb20:;
                            }
gm_lb19:;
                            uint64_t t156 = gm_l7;
                            uint64_t t157 = (uint64_t)((uint64_t)t156 + (uint64_t)((uint64_t)1ULL));
                            gm_l7 = t157;
                        }
                    }
gm_lb17:;
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 24, 0);
                    ((uint8_t *)&gm_l45)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l45 + 8), ((uint8_t)1));
                    goto gm_lb1;
                }
gm_lb16:;
            }
            {
                {
                    uint8_t t158 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t159 = (uint8_t)(t158 == ((uint8_t)11ULL));
                    if (!t159) {
                        goto gm_lb22;
                    }
                    uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l9 = t160;
                    gm_t88rcucg1b7uk t161 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 8));
                    gm_l10 = t161;
                    void * t162 = gm_l0;
                    gm_t88rcucg1b7uk t163 = gm_l10;
                    uint64_t t164 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t162, t163);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t165 = gm_f_us_cuv01fp(t164);
                    gm_l11 = t165;
                    gm_l13 = ((uint64_t)0ULL);
                    uint64_t t166 = gm_l9;
                    uint64_t t167 = gm_f_us_cuv01fp(t166);
                    gm_l12 = t167;
                    {
                        for (;;) {
                            uint64_t t168 = gm_l13;
                            uint64_t t169 = gm_l12;
                            uint8_t t170 = (t168 < t169);
                            if (!t170) {
                                goto gm_lb23;
                            }
                            {
                                {
                                    {
                                        uint64_t t171 = gm_l13;
                                        gm_l14 = t171;
                                        void * t172 = gm_l0;
                                        gm_tl874t2atnlh3 t173 = gm_l1;
                                        gm_t88rcucg1b7uk t174 = gm_l10;
                                        void * t175 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                        uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint64_t t177 = gm_l14;
                                        uint64_t t178 = gm_l11;
                                        uint64_t r179; bool o180 = __builtin_mul_overflow(t177, t178, &r179);
                                        if (o180) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 307, 46);
                                        uint64_t t181 = r179;
                                        uint64_t t182 = gm_l14;
                                        uint64_t r183; bool o184 = __builtin_add_overflow(t182, ((uint64_t)1ULL), &r183);
                                        if (o184) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 307, 56);
                                        uint64_t t185 = r183;
                                        uint64_t t186 = gm_l11;
                                        uint64_t r187; bool o188 = __builtin_mul_overflow(t185, t186, &r187);
                                        if (o188) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 307, 55);
                                        uint64_t t189 = r187;
                                        uint64_t t190 = (uintptr_t)t181;
                                        uint64_t t191 = (uintptr_t)t189;
                                        if (t190 > t191 || t191 > (uintptr_t)t176) gm_trap_slice(t190, t191, t176, gm_srcj10g653a00lt, 307, 44);
                                        uint64_t t192 = ((uintptr_t)t189) - (uintptr_t)t181;
                                        gm_b16_8 t193;
                                        GM_ST(void *, (uint8_t *)&t193, (void *)(((uint8_t *)t175 + (uintptr_t)t181 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t193 + 8, (uintptr_t)(t192));
                                        void * t194 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t196 = gm_l14;
                                        uint64_t t197 = gm_l11;
                                        uint64_t r198; bool o199 = __builtin_mul_overflow(t196, t197, &r198);
                                        if (o199) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 307, 73);
                                        uint64_t t200 = r198;
                                        uint64_t t201 = gm_l14;
                                        uint64_t r202; bool o203 = __builtin_add_overflow(t201, ((uint64_t)1ULL), &r202);
                                        if (o203) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 307, 83);
                                        uint64_t t204 = r202;
                                        uint64_t t205 = gm_l11;
                                        uint64_t r206; bool o207 = __builtin_mul_overflow(t204, t205, &r206);
                                        if (o207) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 307, 82);
                                        uint64_t t208 = r206;
                                        uint64_t t209 = (uintptr_t)t200;
                                        uint64_t t210 = (uintptr_t)t208;
                                        if (t209 > t210 || t210 > (uintptr_t)t195) gm_trap_slice(t209, t210, t195, gm_srcj10g653a00lt, 307, 71);
                                        uint64_t t211 = ((uintptr_t)t208) - (uintptr_t)t200;
                                        gm_b16_8 t212;
                                        GM_ST(void *, (uint8_t *)&t212, (void *)(((uint8_t *)t194 + (uintptr_t)t200 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(t211));
                                        gm_f_equal_e5vf82h((void *)&gm_l48, (void *)NULL, cx, NULL, t172, t173, t174, t193, t212);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t213 = (uint8_t)!((((uint8_t *)&gm_l48))[0] != 0);
                                        if (t213) {
                                        } else {
                                            gm_t76123gfet73g t214 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l48) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t214);
                                            goto gm_fdone;
                                        }
                                        uint8_t t215 = GM_LD(uint8_t, (((uint8_t *)&gm_l48) + 8));
                                        uint8_t t216 = (uint8_t)!t215;
                                        if (t216) {
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                                            GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)0));
                                            goto gm_fdone;
                                        }
                                        goto gm_lb26;
                                    }
gm_lb27:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 306, 9);
                                }
gm_lb26:;
                            }
gm_lb25:;
                            uint64_t t217 = gm_l13;
                            uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)1ULL));
                            gm_l13 = t218;
                        }
                    }
gm_lb23:;
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 24, 0);
                    ((uint8_t *)&gm_l45)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l45 + 8), ((uint8_t)1));
                    goto gm_lb1;
                }
gm_lb22:;
            }
            {
                {
                    uint8_t t219 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t220 = (uint8_t)(t219 == ((uint8_t)10ULL));
                    if (!t220) {
                        goto gm_lb28;
                    }
                    gm_t88rcucg1b7uk t221 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l15 = t221;
                    void * t222 = gm_l0;
                    gm_b16_8 t223 = gm_l3;
                    gm_b16_8 t224 = GM_LD(gm_b16_8, ((uint8_t *)&t223));
                    gm_t2lqu8jsj511d t225 = gm_f_slice_parts_1se5hu4(t222, t224);
                    gm_l16 = t225;
                    void * t226 = gm_l0;
                    gm_b16_8 t227 = gm_l4;
                    gm_b16_8 t228 = GM_LD(gm_b16_8, ((uint8_t *)&t227));
                    gm_t2lqu8jsj511d t229 = gm_f_slice_parts_1se5hu4(t226, t228);
                    gm_l17 = t229;
                    uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                    uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint8_t t232 = (!(t230 == t231));
                    if (t232) {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)0));
                        goto gm_fdone;
                    }
                    {
                        void * t233 = gm_l0;
                        gm_t88rcucg1b7uk t234 = gm_l15;
                        gm_f_kind_htv6093((void *)&gm_l49, t233, GM_CONV(gm_csguankko4lmhd, t234));
                    }
                    {
                        {
                            uint8_t t235 = GM_LD(uint8_t, (((uint8_t *)&gm_l49) + 0));
                            uint8_t t236 = (uint8_t)(t235 == ((uint8_t)3ULL));
                            if (!t236) {
                                goto gm_lb30;
                            }
                            gm_l18 = ((uint8_t)1);
                            goto gm_lb29;
                        }
gm_lb30:;
                        {
                            gm_l18 = ((uint8_t)0);
                            goto gm_lb29;
                        }
gm_lb31:;
                        gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 315, 21);
                    }
gm_lb29:;
                    {
                        {
                            uint64_t t237 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                            uint64_t t238 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
                            uint8_t t239 = ((t237 == t238));
                            if (t239) {
                                gm_l50 = ((uint8_t)1);
                            } else {
                                uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint8_t t241 = ((t240 == ((uint64_t)0ULL)));
                                gm_l50 = t241;
                            }
                            uint8_t t242 = gm_l50;
                            if (!t242) {
                                goto gm_lb33;
                            }
                            uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t244 = ((t243 == ((uint64_t)0ULL)));
                            if (t244) {
                                gm_l51 = ((uint8_t)1);
                            } else {
                                uint8_t t245 = gm_l18;
                                uint8_t t246 = (uint8_t)!t245;
                                gm_l51 = t246;
                            }
                            uint8_t t247 = gm_l51;
                            if (!t247) {
                                goto gm_lb33;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                            GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)1));
                            goto gm_fdone;
                        }
gm_lb33:;
                    }
gm_lb32:;
                    {
                        void * t248 = gm_l0;
                        gm_tl874t2atnlh3 t249 = gm_l1;
                        gm_t88rcucg1b7uk t250 = gm_l2;
                        gm_b16_8 t251 = gm_l3;
                        gm_f_seq_of_ifahtjs((void *)&gm_l52, (void *)NULL, cx, NULL, t248, t249, t250, t251);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t252 = (uint8_t)!((((uint8_t *)&gm_l52))[0] != 0);
                    if (t252) {
                    } else {
                        gm_t76123gfet73g t253 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l52) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t253);
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&F.l19), (((uint8_t *)&gm_l52) + 8), 40);
                    }
                    {
                        void * t254 = gm_l0;
                        gm_tl874t2atnlh3 t255 = gm_l1;
                        gm_t88rcucg1b7uk t256 = gm_l2;
                        gm_b16_8 t257 = gm_l4;
                        gm_f_seq_of_ifahtjs((void *)&gm_l53, (void *)NULL, cx, NULL, t254, t255, t256, t257);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t258 = (uint8_t)!((((uint8_t *)&gm_l53))[0] != 0);
                    if (t258) {
                    } else {
                        gm_t76123gfet73g t259 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l53) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t259);
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&F.l20), (((uint8_t *)&gm_l53) + 8), 40);
                    }
                    {
                        {
                            uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                            uint8_t t261 = ((t260 == ((uint64_t)1ULL)));
                            if (!t261) {
                                goto gm_lb35;
                            }
                            {
                                void * t262 = gm_l0;
                                gm_t88rcucg1b7uk t263 = gm_l15;
                                gm_f_kind_htv6093((void *)&gm_l55, t262, GM_CONV(gm_csguankko4lmhd, t263));
                            }
                            {
                                {
                                    uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)&gm_l55) + 0));
                                    uint8_t t265 = (uint8_t)(t264 == ((uint8_t)0ULL));
                                    if (!t265) {
                                        goto gm_lb37;
                                    }
                                    gm_l54 = ((uint8_t)1);
                                    goto gm_lb36;
                                }
gm_lb37:;
                                {
                                    gm_l54 = ((uint8_t)0);
                                    goto gm_lb36;
                                }
gm_lb38:;
                                gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 320, 28);
                            }
gm_lb36:;
                            uint8_t t266 = gm_l54;
                            if (!t266) {
                                goto gm_lb35;
                            }
                            uint64_t t267 = GM_LD(uint64_t, ((((uint8_t *)&F.l19) + 24) + 8));
                            uint64_t t268 = GM_LD(uint64_t, ((((uint8_t *)&F.l20) + 24) + 8));
                            uint8_t t269 = ((t267 == t268));
                            if (t269) {
                                gm_b16_8 t270 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 24));
                                gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                                gm_b16_8 t272 = GM_LD(gm_b16_8, (((uint8_t *)&F.l20) + 24));
                                gm_b16_8 t273 = GM_LD(gm_b16_8, ((uint8_t *)&t272));
                                uint8_t t274 = gm_f_bytes_equal_cksjlgj(t271, t273);
                                gm_l56 = t274;
                            } else {
                                gm_l56 = ((uint8_t)0);
                            }
                            {
                                uint8_t t275 = gm_l56;
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                                ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t275);
                                goto gm_fdone;
                            }
                        }
gm_lb35:;
                    }
gm_lb34:;
                    gm_l22 = ((uint64_t)0ULL);
                    uint64_t t276 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                    uint64_t t277 = gm_f_us_cuv01fp(t276);
                    gm_l21 = t277;
                    {
                        for (;;) {
                            uint64_t t278 = gm_l22;
                            uint64_t t279 = gm_l21;
                            uint8_t t280 = (t278 < t279);
                            if (!t280) {
                                goto gm_lb39;
                            }
                            {
                                {
                                    {
                                        uint64_t t281 = gm_l22;
                                        gm_l23 = t281;
                                        void * t282 = gm_l0;
                                        gm_tl874t2atnlh3 t283 = gm_l1;
                                        gm_t88rcucg1b7uk t284 = gm_l15;
                                        void * t285 = GM_LD(void *, (((uint8_t *)&F.l19) + 24));
                                        uint64_t t286 = GM_LD(uint64_t, ((((uint8_t *)&F.l19) + 24) + 8));
                                        uint64_t t287 = gm_l23;
                                        uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                        uint64_t r289; bool o290 = __builtin_mul_overflow(t287, t288, &r289);
                                        if (o290) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 322, 52);
                                        uint64_t t291 = r289;
                                        uint64_t t292 = gm_l23;
                                        uint64_t r293; bool o294 = __builtin_add_overflow(t292, ((uint64_t)1ULL), &r293);
                                        if (o294) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 322, 65);
                                        uint64_t t295 = r293;
                                        uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                        uint64_t r297; bool o298 = __builtin_mul_overflow(t295, t296, &r297);
                                        if (o298) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 322, 64);
                                        uint64_t t299 = r297;
                                        uint64_t t300 = (uintptr_t)t291;
                                        uint64_t t301 = (uintptr_t)t299;
                                        if (t300 > t301 || t301 > (uintptr_t)t286) gm_trap_slice(t300, t301, t286, gm_srcj10g653a00lt, 322, 44);
                                        uint64_t t302 = ((uintptr_t)t299) - (uintptr_t)t291;
                                        gm_b16_8 t303;
                                        GM_ST(void *, (uint8_t *)&t303, (void *)(((uint8_t *)t285 + (uintptr_t)t291 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t303 + 8, (uintptr_t)(t302));
                                        void * t304 = GM_LD(void *, (((uint8_t *)&F.l20) + 24));
                                        uint64_t t305 = GM_LD(uint64_t, ((((uint8_t *)&F.l20) + 24) + 8));
                                        uint64_t t306 = gm_l23;
                                        uint64_t t307 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                        uint64_t r308; bool o309 = __builtin_mul_overflow(t306, t307, &r308);
                                        if (o309) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 322, 91);
                                        uint64_t t310 = r308;
                                        uint64_t t311 = gm_l23;
                                        uint64_t r312; bool o313 = __builtin_add_overflow(t311, ((uint64_t)1ULL), &r312);
                                        if (o313) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 322, 104);
                                        uint64_t t314 = r312;
                                        uint64_t t315 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                        uint64_t r316; bool o317 = __builtin_mul_overflow(t314, t315, &r316);
                                        if (o317) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 322, 103);
                                        uint64_t t318 = r316;
                                        uint64_t t319 = (uintptr_t)t310;
                                        uint64_t t320 = (uintptr_t)t318;
                                        if (t319 > t320 || t320 > (uintptr_t)t305) gm_trap_slice(t319, t320, t305, gm_srcj10g653a00lt, 322, 83);
                                        uint64_t t321 = ((uintptr_t)t318) - (uintptr_t)t310;
                                        gm_b16_8 t322;
                                        GM_ST(void *, (uint8_t *)&t322, (void *)(((uint8_t *)t304 + (uintptr_t)t310 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t322 + 8, (uintptr_t)(t321));
                                        gm_f_equal_e5vf82h((void *)&gm_l57, (void *)NULL, cx, NULL, t282, t283, t284, t303, t322);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t323 = (uint8_t)!((((uint8_t *)&gm_l57))[0] != 0);
                                        if (t323) {
                                        } else {
                                            gm_t76123gfet73g t324 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l57) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t324);
                                            goto gm_fdone;
                                        }
                                        uint8_t t325 = GM_LD(uint8_t, (((uint8_t *)&gm_l57) + 8));
                                        uint8_t t326 = (uint8_t)!t325;
                                        if (t326) {
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                                            GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)0));
                                            goto gm_fdone;
                                        }
                                        goto gm_lb42;
                                    }
gm_lb43:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 321, 9);
                                }
gm_lb42:;
                            }
gm_lb41:;
                            uint64_t t327 = gm_l22;
                            uint64_t t328 = (uint64_t)((uint64_t)t327 + (uint64_t)((uint64_t)1ULL));
                            gm_l22 = t328;
                        }
                    }
gm_lb39:;
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l45 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l45 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l45 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&gm_l45 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l45 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l45 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l45 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l45 + 24, 0);
                        ((uint8_t *)&gm_l45)[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&gm_l45 + 8), ((uint8_t)1));
                    }
                    goto gm_lb1;
                }
gm_lb28:;
            }
            {
                {
                    uint8_t t329 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t330 = (uint8_t)(t329 == ((uint8_t)13ULL));
                    if (!t330) {
                        goto gm_lb44;
                    }
                    gm_t88rcucg1b7uk t331 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                    gm_l24 = t331;
                    void * t332 = gm_l0;
                    void * t333 = GM_LD(void *, (((uint8_t *)t332) + 8));
                    gm_t88rcucg1b7uk t334 = gm_l24;
                    uint8_t t335 = gm_f_is_nullable_pointer_nkie06s(t333, GM_CONV(gm_csguankko4lmhd, t334));
                    if (t335) {
                        void * t336 = gm_l0;
                        gm_b16_8 t337 = gm_l3;
                        gm_b16_8 t338 = GM_LD(gm_b16_8, ((uint8_t *)&t337));
                        uint64_t t339 = gm_f_ptr_of_b77b4c9(t336, t338);
                        void * t340 = gm_l0;
                        gm_b16_8 t341 = gm_l4;
                        gm_b16_8 t342 = GM_LD(gm_b16_8, ((uint8_t *)&t341));
                        uint64_t t343 = gm_f_ptr_of_b77b4c9(t340, t342);
                        uint8_t t344 = ((t339 == t343));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t344);
                        goto gm_fdone;
                    }
                    void * t345 = gm_l0;
                    gm_t88rcucg1b7uk t346 = gm_l2;
                    gm_b16_8 t347 = gm_l3;
                    gm_b16_8 t348 = GM_LD(gm_b16_8, ((uint8_t *)&t347));
                    uint8_t t349 = gm_f_opt_present_lb4i2ip((void *)NULL, cx, NULL, t345, t346, t348);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l25 = t349;
                    void * t350 = gm_l0;
                    gm_t88rcucg1b7uk t351 = gm_l2;
                    gm_b16_8 t352 = gm_l4;
                    gm_b16_8 t353 = GM_LD(gm_b16_8, ((uint8_t *)&t352));
                    uint8_t t354 = gm_f_opt_present_lb4i2ip((void *)NULL, cx, NULL, t350, t351, t353);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l26 = t354;
                    {
                        {
                            uint8_t t355 = gm_l25;
                            uint8_t t356 = (uint8_t)!t355;
                            if (!t356) {
                                goto gm_lb46;
                            }
                            uint8_t t357 = gm_l26;
                            uint8_t t358 = (uint8_t)!t357;
                            if (!t358) {
                                goto gm_lb46;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                            GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)1));
                            goto gm_fdone;
                        }
gm_lb46:;
                    }
gm_lb45:;
                    {
                        {
                            uint8_t t359 = gm_l25;
                            if (!t359) {
                                goto gm_lb48;
                            }
                            uint8_t t360 = gm_l26;
                            if (!t360) {
                                goto gm_lb48;
                            }
                            void * t361 = gm_l0;
                            gm_tl874t2atnlh3 t362 = gm_l1;
                            gm_t88rcucg1b7uk t363 = gm_l24;
                            void * t364 = gm_l0;
                            gm_t88rcucg1b7uk t365 = gm_l2;
                            gm_b16_8 t366 = gm_l3;
                            gm_b16_8 t367 = gm_f_opt_payload_1pbnobb((void *)NULL, cx, NULL, t364, t365, t366);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t368 = gm_l0;
                            gm_t88rcucg1b7uk t369 = gm_l2;
                            gm_b16_8 t370 = gm_l4;
                            gm_b16_8 t371 = gm_f_opt_payload_1pbnobb((void *)NULL, cx, NULL, t368, t369, t370);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_f_equal_e5vf82h((void *)&(*(gm_t1ec8br9ddkav *)gm_out), (void *)NULL, cx, NULL, t361, t362, t363, t367, t371);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
gm_lb48:;
                    }
gm_lb47:;
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l45 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l45 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l45 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l45 + 24, 0);
                    ((uint8_t *)&gm_l45)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l45 + 8), ((uint8_t)0));
                    goto gm_lb1;
                }
gm_lb44:;
            }
            {
                {
                    uint8_t t372 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t373 = (uint8_t)(t372 == ((uint8_t)14ULL));
                    if (!t373) {
                        goto gm_lb49;
                    }
                    gm_t88rcucg1b7uk t374 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                    gm_l27 = t374;
                    gm_t88rcucg1b7uk t375 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l28 = t375;
                    void * t376 = gm_l0;
                    gm_t88rcucg1b7uk t377 = gm_l2;
                    gm_b16_8 t378 = gm_l3;
                    gm_b16_8 t379 = GM_LD(gm_b16_8, ((uint8_t *)&t378));
                    uint8_t t380 = gm_f_res_is_err_8jbgndp((void *)NULL, cx, NULL, t376, t377, t379);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t380;
                    uint8_t t381 = gm_l29;
                    void * t382 = gm_l0;
                    gm_t88rcucg1b7uk t383 = gm_l2;
                    gm_b16_8 t384 = gm_l4;
                    gm_b16_8 t385 = GM_LD(gm_b16_8, ((uint8_t *)&t384));
                    uint8_t t386 = gm_f_res_is_err_8jbgndp((void *)NULL, cx, NULL, t382, t383, t385);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t387 = (!(t381 == t386));
                    if (t387) {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)0));
                        goto gm_fdone;
                    }
                    void * t388 = gm_l0;
                    gm_tl874t2atnlh3 t389 = gm_l1;
                    uint8_t t390 = gm_l29;
                    if (t390) {
                        gm_t88rcucg1b7uk t391 = gm_l27;
                        gm_l58 = t391;
                    } else {
                        gm_t88rcucg1b7uk t392 = gm_l28;
                        gm_l58 = t392;
                    }
                    gm_t88rcucg1b7uk t393 = gm_l58;
                    void * t394 = gm_l0;
                    gm_t88rcucg1b7uk t395 = gm_l2;
                    gm_b16_8 t396 = gm_l3;
                    gm_b16_8 t397 = gm_f_res_payload_pb2hcmh((void *)NULL, cx, NULL, t394, t395, t396);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t398 = gm_l0;
                    gm_t88rcucg1b7uk t399 = gm_l2;
                    gm_b16_8 t400 = gm_l4;
                    gm_b16_8 t401 = gm_f_res_payload_pb2hcmh((void *)NULL, cx, NULL, t398, t399, t400);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_f_equal_e5vf82h((void *)&gm_l45, (void *)NULL, cx, NULL, t388, t389, t393, t397, t401);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb49:;
                {
                    uint8_t t402 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t403 = (uint8_t)(t402 == ((uint8_t)17ULL));
                    if (!t403) {
                        goto gm_lb50;
                    }
                    {
                        {
                            void * t404 = gm_l0;
                            gm_t88rcucg1b7uk t405 = gm_l2;
                            gm_tkn42u7na3t81 t406 = gm_f_bits_struct_ty_22ue20s(t404, GM_CONV(gm_csguankko4lmhd, t405));
                            gm_l59 = t406;
                            uint8_t t407 = (uint8_t)((((uint8_t *)&gm_l59))[4] != 0);
                            if (!t407) {
                                goto gm_lb52;
                            }
                            gm_t88rcucg1b7uk t408 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l59));
                            gm_l30 = t408;
                            void * t409 = gm_l0;
                            gm_tl874t2atnlh3 t410 = gm_l1;
                            gm_t88rcucg1b7uk t411 = gm_l30;
                            gm_b16_8 t412 = gm_l3;
                            gm_b16_8 t413 = gm_l4;
                            gm_f_equal_e5vf82h((void *)&(*(gm_t1ec8br9ddkav *)gm_out), (void *)NULL, cx, NULL, t409, t410, t411, t412, t413);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
gm_lb52:;
                    }
gm_lb51:;
                    {
                        {
                            {
                                void * t414 = gm_l0;
                                gm_t88rcucg1b7uk t415 = gm_l2;
                                gm_f_union_def_h8mvf4t((void *)&gm_l60, t414, GM_CONV(gm_csguankko4lmhd, t415));
                            }
                            uint8_t t416 = (uint8_t)((((uint8_t *)&gm_l60))[24] != 0);
                            if (!t416) {
                                goto gm_lb54;
                            }
                            {
                                memmove(((uint8_t *)&gm_l31), ((uint8_t *)&gm_l60), 24);
                            }
                            void * t417 = gm_l0;
                            gm_t88rcucg1b7uk t418 = gm_l2;
                            gm_b16_8 t419 = gm_l3;
                            gm_b16_8 t420 = GM_LD(gm_b16_8, ((uint8_t *)&t419));
                            gm_t9805qtonbsag t421 = gm_f_variant_index_s2p6fs4((void *)NULL, cx, NULL, t417, t418, t420);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l61 = t421;
                            uint8_t t422 = (uint8_t)((((uint8_t *)&gm_l61))[4] != 0);
                            if (t422) {
                                uint32_t t423 = GM_LD(uint32_t, ((uint8_t *)&gm_l61));
                                gm_l32 = t423;
                            } else {
                                void * t424 = gm_l0;
                                gm_tl874t2atnlh3 t425 = gm_l1;
                                gm_t88rcucg1b7uk t426 = gm_l2;
                                gm_b16_8 t427 = gm_l3;
                                gm_b16_8 t428 = GM_LD(gm_b16_8, ((uint8_t *)&t427));
                                gm_t76123gfet73g t429;
                                gm_f_invalid_tag_1gif354((void *)&t429, (void *)NULL, cx, NULL, t424, t425, t426, t428);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t429);
                                goto gm_fdone;
                            }
                            void * t430 = gm_l0;
                            gm_t88rcucg1b7uk t431 = gm_l2;
                            gm_b16_8 t432 = gm_l4;
                            gm_b16_8 t433 = GM_LD(gm_b16_8, ((uint8_t *)&t432));
                            gm_t9805qtonbsag t434 = gm_f_variant_index_s2p6fs4((void *)NULL, cx, NULL, t430, t431, t433);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l62 = t434;
                            uint8_t t435 = (uint8_t)((((uint8_t *)&gm_l62))[4] != 0);
                            if (t435) {
                                uint32_t t436 = GM_LD(uint32_t, ((uint8_t *)&gm_l62));
                                gm_l33 = t436;
                            } else {
                                void * t437 = gm_l0;
                                gm_tl874t2atnlh3 t438 = gm_l1;
                                gm_t88rcucg1b7uk t439 = gm_l2;
                                gm_b16_8 t440 = gm_l4;
                                gm_b16_8 t441 = GM_LD(gm_b16_8, ((uint8_t *)&t440));
                                gm_t76123gfet73g t442;
                                gm_f_invalid_tag_1gif354((void *)&t442, (void *)NULL, cx, NULL, t437, t438, t439, t441);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t442);
                                goto gm_fdone;
                            }
                            uint32_t t443 = gm_l32;
                            uint32_t t444 = gm_l33;
                            uint8_t t445 = (!(t443 == t444));
                            if (t445) {
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                                ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)0));
                                goto gm_fdone;
                            }
                            void * t446 = GM_LD(void *, (((uint8_t *)&gm_l31) + 8));
                            uint64_t t447 = GM_LD(uint64_t, ((((uint8_t *)&gm_l31) + 8) + 8));
                            uint32_t t448 = gm_l32;
                            uint64_t t449 = (uint64_t)t448;
                            uint64_t t450 = gm_f_us_cuv01fp(t449);
                            if ((uintptr_t)t450 >= (uintptr_t)(t447)) gm_trap_index((uintptr_t)t450, t447, gm_srcj10g653a00lt, 345, 19);
                            uint8_t t451 = (uint8_t)((((((uint8_t *)t446) + (uintptr_t)t450 * 72) + 16))[4] != 0);
                            if (t451) {
                                gm_t88rcucg1b7uk t452 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t446) + (uintptr_t)t450 * 72) + 16));
                                gm_l34 = t452;
                            } else {
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                                ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)1));
                                goto gm_fdone;
                            }
                            void * t453 = gm_l0;
                            gm_t88rcucg1b7uk t454 = gm_l2;
                            uint64_t t455 = gm_f_payload_offset_la0c8ft((void *)NULL, cx, NULL, t453, t454);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t456 = gm_f_us_cuv01fp(t455);
                            gm_l35 = t456;
                            void * t457 = gm_l0;
                            gm_t88rcucg1b7uk t458 = gm_l34;
                            uint64_t t459 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t457, t458);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t460 = gm_f_us_cuv01fp(t459);
                            gm_l36 = t460;
                            {
                                void * t461 = gm_l0;
                                gm_tl874t2atnlh3 t462 = gm_l1;
                                gm_t88rcucg1b7uk t463 = gm_l34;
                                void * t464 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t465 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t466 = gm_l35;
                                uint64_t t467 = gm_l35;
                                uint64_t t468 = gm_l36;
                                uint64_t r469; bool o470 = __builtin_add_overflow(t467, t468, &r469);
                                if (o470) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 348, 45);
                                uint64_t t471 = r469;
                                uint64_t t472 = (uintptr_t)t466;
                                uint64_t t473 = (uintptr_t)t471;
                                if (t472 > t473 || t473 > (uintptr_t)t465) gm_trap_slice(t472, t473, t465, gm_srcj10g653a00lt, 348, 38);
                                uint64_t t474 = ((uintptr_t)t471) - (uintptr_t)t466;
                                gm_b16_8 t475;
                                GM_ST(void *, (uint8_t *)&t475, (void *)(((uint8_t *)t464 + (uintptr_t)t466 * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t475 + 8, (uintptr_t)(t474));
                                void * t476 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t477 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t478 = gm_l35;
                                uint64_t t479 = gm_l35;
                                uint64_t t480 = gm_l36;
                                uint64_t r481; bool o482 = __builtin_add_overflow(t479, t480, &r481);
                                if (o482) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 348, 62);
                                uint64_t t483 = r481;
                                uint64_t t484 = (uintptr_t)t478;
                                uint64_t t485 = (uintptr_t)t483;
                                if (t484 > t485 || t485 > (uintptr_t)t477) gm_trap_slice(t484, t485, t477, gm_srcj10g653a00lt, 348, 55);
                                uint64_t t486 = ((uintptr_t)t483) - (uintptr_t)t478;
                                gm_b16_8 t487;
                                GM_ST(void *, (uint8_t *)&t487, (void *)(((uint8_t *)t476 + (uintptr_t)t478 * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t487 + 8, (uintptr_t)(t486));
                                gm_f_equal_e5vf82h((void *)&(*(gm_t1ec8br9ddkav *)gm_out), (void *)NULL, cx, NULL, t461, t462, t463, t475, t487);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                        }
gm_lb54:;
                    }
gm_lb53:;
                    void * t488 = gm_l0;
                    gm_t88rcucg1b7uk t489 = gm_l2;
                    void * t490 = gm_f_adt_of_8k5vqud(t488, GM_CONV(gm_csguankko4lmhd, t489));
                    gm_l63 = t490;
                    uint8_t t491 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l63)) != 0);
                    if (t491) {
                        void * t492 = GM_LD(void *, ((uint8_t *)&gm_l63));
                        gm_l37 = t492;
                    } else {
                        void * t493 = gm_l0;
                        gm_tl874t2atnlh3 t494 = gm_l1;
                        void * t495 = gm_l0;
                        void * t496 = GM_LD(void *, (((uint8_t *)t495) + 8));
                        gm_t88rcucg1b7uk t497 = gm_l2;
                        gm_b16_8 t498 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t496, t497);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t499;
                        GM_ST(gm_b16_8, ((uint8_t *)&t499 + 0), t498);
                        gm_b16_8 t500 = gm_f_format_h8e7ps1((void *)NULL, cx, NULL, t499);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t501 = GM_LD(gm_b16_8, ((uint8_t *)&t500));
                        gm_t76123gfet73g t502;
                        gm_f_trap_qh84l9d((void *)&t502, (void *)NULL, cx, NULL, t493, t494, t501);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t502);
                        goto gm_fdone;
                    }
                    {
                        {
                            {
                                void * t503 = gm_l37;
                                uint8_t t504 = GM_LD(uint8_t, ((((uint8_t *)t503) + 24) + 0));
                                uint8_t t505 = (uint8_t)(t504 == ((uint8_t)0ULL));
                                if (!t505) {
                                    goto gm_lb56;
                                }
                                memmove(((uint8_t *)&F.l38), ((((uint8_t *)t503) + 24) + 8), 48);
                            }
                            gm_l40 = ((uint64_t)0ULL);
                            uint64_t t506 = GM_LD(uint64_t, (((uint8_t *)&F.l38) + 8));
                            gm_l39 = t506;
                            {
                                for (;;) {
                                    uint64_t t507 = gm_l40;
                                    uint64_t t508 = gm_l39;
                                    uint8_t t509 = (t507 < t508);
                                    if (!t509) {
                                        goto gm_lb57;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t510 = gm_l40;
                                                gm_l41 = t510;
                                                void * t511 = gm_l0;
                                                gm_t88rcucg1b7uk t512 = gm_l2;
                                                uint64_t t513 = gm_l41;
                                                if (!((uint64_t)(t513) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj10g653a00lt, 353, 37);
                                                uint32_t t514 = (uint32_t)t513;
                                                gm_tfbnciphf3261 t515 = gm_f_field_layout_h34salb((void *)NULL, cx, NULL, t511, t512, t514);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l42 = t515;
                                                uint64_t t516 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                uint64_t t517 = gm_f_us_cuv01fp(t516);
                                                gm_l43 = t517;
                                                void * t518 = gm_l0;
                                                gm_t88rcucg1b7uk t519 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l42));
                                                uint64_t t520 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t518, t519);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint64_t t521 = gm_f_us_cuv01fp(t520);
                                                gm_l44 = t521;
                                                void * t522 = gm_l0;
                                                gm_tl874t2atnlh3 t523 = gm_l1;
                                                gm_t88rcucg1b7uk t524 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l42));
                                                void * t525 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                                uint64_t t526 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                                uint64_t t527 = gm_l43;
                                                uint64_t t528 = gm_l43;
                                                uint64_t t529 = gm_l44;
                                                uint64_t r530; bool o531 = __builtin_add_overflow(t528, t529, &r530);
                                                if (o531) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 356, 52);
                                                uint64_t t532 = r530;
                                                uint64_t t533 = (uintptr_t)t527;
                                                uint64_t t534 = (uintptr_t)t532;
                                                if (t533 > t534 || t534 > (uintptr_t)t526) gm_trap_slice(t533, t534, t526, gm_srcj10g653a00lt, 356, 45);
                                                uint64_t t535 = ((uintptr_t)t532) - (uintptr_t)t527;
                                                gm_b16_8 t536;
                                                GM_ST(void *, (uint8_t *)&t536, (void *)(((uint8_t *)t525 + (uintptr_t)t527 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t536 + 8, (uintptr_t)(t535));
                                                void * t537 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                uint64_t t538 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                uint64_t t539 = gm_l43;
                                                uint64_t t540 = gm_l43;
                                                uint64_t t541 = gm_l44;
                                                uint64_t r542; bool o543 = __builtin_add_overflow(t540, t541, &r542);
                                                if (o543) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 356, 69);
                                                uint64_t t544 = r542;
                                                uint64_t t545 = (uintptr_t)t539;
                                                uint64_t t546 = (uintptr_t)t544;
                                                if (t545 > t546 || t546 > (uintptr_t)t538) gm_trap_slice(t545, t546, t538, gm_srcj10g653a00lt, 356, 62);
                                                uint64_t t547 = ((uintptr_t)t544) - (uintptr_t)t539;
                                                gm_b16_8 t548;
                                                GM_ST(void *, (uint8_t *)&t548, (void *)(((uint8_t *)t537 + (uintptr_t)t539 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t548 + 8, (uintptr_t)(t547));
                                                gm_f_equal_e5vf82h((void *)&gm_l65, (void *)NULL, cx, NULL, t522, t523, t524, t536, t548);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t549 = (uint8_t)!((((uint8_t *)&gm_l65))[0] != 0);
                                                if (t549) {
                                                } else {
                                                    gm_t76123gfet73g t550 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l65) + 8));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t550);
                                                    goto gm_fdone;
                                                }
                                                uint8_t t551 = GM_LD(uint8_t, (((uint8_t *)&gm_l65) + 8));
                                                uint8_t t552 = (uint8_t)!t551;
                                                if (t552) {
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                                                    ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                                                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)0));
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb60;
                                            }
gm_lb61:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 352, 9);
                                        }
gm_lb60:;
                                    }
gm_lb59:;
                                    uint64_t t553 = gm_l40;
                                    uint64_t t554 = (uint64_t)((uint64_t)t553 + (uint64_t)((uint64_t)1ULL));
                                    gm_l40 = t554;
                                }
                            }
gm_lb57:;
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l64 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l64 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l64 + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&gm_l64 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l64 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l64 + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l64 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l64 + 24, 0);
                                ((uint8_t *)&gm_l64)[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&gm_l64 + 8), ((uint8_t)1));
                            }
                            goto gm_lb55;
                        }
gm_lb56:;
                        {
                            void * t555 = gm_l0;
                            gm_tl874t2atnlh3 t556 = gm_l1;
                            void * t557 = gm_l0;
                            void * t558 = GM_LD(void *, (((uint8_t *)t557) + 8));
                            gm_t88rcucg1b7uk t559 = gm_l2;
                            gm_b16_8 t560 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t558, t559);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t561;
                            GM_ST(gm_b16_8, ((uint8_t *)&t561 + 0), t560);
                            gm_b16_8 t562 = gm_f_format_dmukbli((void *)NULL, cx, NULL, t561);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t563 = GM_LD(gm_b16_8, ((uint8_t *)&t562));
                            gm_t76123gfet73g t564;
                            gm_f_trap_qh84l9d((void *)&t564, (void *)NULL, cx, NULL, t555, t556, t563);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t564);
                            goto gm_fdone;
                        }
                        gm_l64 = GM_ZERO(gm_t1ec8br9ddkav);
                    }
gm_lb55:;
                    memmove(((uint8_t *)&gm_l45), ((uint8_t *)&gm_l64), 32);
                    goto gm_lb1;
                }
gm_lb50:;
            }
            {
                {
                    {
                        void * t565 = gm_l0;
                        gm_tl874t2atnlh3 t566 = gm_l1;
                        void * t567 = gm_l0;
                        void * t568 = GM_LD(void *, (((uint8_t *)t567) + 8));
                        gm_t88rcucg1b7uk t569 = gm_l2;
                        gm_b16_8 t570 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t568, t569);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t571;
                        GM_ST(gm_b16_8, ((uint8_t *)&t571 + 0), t570);
                        gm_b16_8 t572 = gm_f_format_dmukbli((void *)NULL, cx, NULL, t571);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t573 = GM_LD(gm_b16_8, ((uint8_t *)&t572));
                        gm_t76123gfet73g t574;
                        gm_f_trap_qh84l9d((void *)&t574, (void *)NULL, cx, NULL, t565, t566, t573);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l45 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l45 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l45 + 4, 0);
                        ((uint8_t *)&gm_l45)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l45 + 8), t574);
                    }
                    goto gm_lb1;
                }
gm_lb62:;
                gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 292, 90);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l45), 32);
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
__attribute__((aligned(4))) uint8_t gm_f_float_lanes_jiq4jkd(void * a0, gm_ts6oqppjh0ba3 a1, uint16_t a2, uint64_t a3, gm_b16_8 a4, gm_b16_8 a5, gm_b16_8 a6) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_float_lanes_jiq4jkd F;
    void * gm_l0; /* m */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    uint16_t gm_l2; /* w */
    uint64_t gm_l3; /* n */
    gm_b16_8 gm_l4; /* x */
    gm_b16_8 gm_l5; /* y */
    gm_b16_8 gm_l6; /* dst */
    uint8_t gm_l7; /* k */
    uint64_t gm_l8; /* esz */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    uint64_t gm_l12; /* o */
    double gm_l13; /* p */
    double gm_l14; /* q */
    double gm_l15; /* r */
    GM_STACK_CHECK_SHALLOW(&F, 1488u);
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
    uint8_t gm_l16;
    uint8_t gm_l17;
    double gm_l18;
    double gm_l19;
    {
        {
            {
                uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
                if (!t18) {
                    goto gm_lb2;
                }
                gm_l7 = ((uint8_t)0ULL);
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t20 = (uint8_t)(t19 == ((uint8_t)1ULL));
                if (!t20) {
                    goto gm_lb3;
                }
                gm_l7 = ((uint8_t)1ULL);
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t22 = (uint8_t)(t21 == ((uint8_t)2ULL));
                if (!t22) {
                    goto gm_lb4;
                }
                gm_l7 = ((uint8_t)2ULL);
                goto gm_lb1;
            }
gm_lb4:;
            {
                uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t24 = (uint8_t)(t23 == ((uint8_t)4ULL));
                if (!t24) {
                    goto gm_lb5;
                }
                gm_l7 = ((uint8_t)3ULL);
                goto gm_lb1;
            }
gm_lb5:;
            {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 88, 13);
        }
gm_lb1:;
        uint16_t t25 = gm_l2;
        uint8_t t26 = ((t25 == ((uint16_t)32ULL)));
        if (t26) {
            gm_l8 = ((uint64_t)4ULL);
        } else {
            gm_l8 = ((uint64_t)8ULL);
        }
        uint64_t t27 = gm_l3;
        uint64_t t28 = gm_l8;
        uint64_t r29; bool o30 = __builtin_mul_overflow(t27, t28, &r29);
        if (o30) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 96, 8);
        uint64_t t31 = r29;
        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t33 = (t31 > t32);
        if (t33) {
            gm_l17 = ((uint8_t)1);
        } else {
            uint64_t t34 = gm_l3;
            uint64_t t35 = gm_l8;
            uint64_t r36; bool o37 = __builtin_mul_overflow(t34, t35, &r36);
            if (o37) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 96, 27);
            uint64_t t38 = r36;
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t40 = (t38 > t39);
            gm_l17 = t40;
        }
        uint8_t t41 = gm_l17;
        if (t41) {
            gm_l16 = ((uint8_t)1);
        } else {
            uint64_t t42 = gm_l3;
            uint64_t t43 = gm_l8;
            uint64_t r44; bool o45 = __builtin_mul_overflow(t42, t43, &r44);
            if (o45) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 96, 46);
            uint64_t t46 = r44;
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t48 = (t46 > t47);
            gm_l16 = t48;
        }
        uint8_t t49 = gm_l16;
        if (t49) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_l10 = ((uint64_t)0ULL);
        uint64_t t50 = gm_l3;
        gm_l9 = t50;
        {
            for (;;) {
                uint64_t t51 = gm_l10;
                uint64_t t52 = gm_l9;
                uint8_t t53 = (t51 < t52);
                if (!t53) {
                    goto gm_lb7;
                }
                {
                    {
                        {
                            uint64_t t54 = gm_l10;
                            gm_l11 = t54;
                            uint64_t t55 = gm_l11;
                            uint64_t t56 = gm_l8;
                            uint64_t r57; bool o58 = __builtin_mul_overflow(t55, t56, &r57);
                            if (o58) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 98, 14);
                            uint64_t t59 = r57;
                            gm_l12 = t59;
                            gm_l13 = ((double)0e0);
                            gm_l14 = ((double)0e0);
                            {
                                {
                                    void * t60 = gm_l0;
                                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)t60) + 17));
                                    if (!t61) {
                                        goto gm_lb13;
                                    }
                                    uint16_t t62 = gm_l2;
                                    uint8_t t63 = ((t62 == ((uint16_t)64ULL)));
                                    if (!t63) {
                                        goto gm_lb13;
                                    }
                                    void * t64 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t65 = gm_l12;
                                    void * t66 = (void *)(((uint8_t *)t64) + (uintptr_t)t65 * 1);
                                    uint64_t t67 = gm_f_ld8_ecs41ho(t66);
                                    double t68;
                                    memset(&t68, 0, sizeof t68); memcpy(&t68, ((uint8_t *)&t67), sizeof t68 < 8 ? sizeof t68 : 8);
                                    gm_l13 = t68;
                                    void * t69 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t70 = gm_l12;
                                    void * t71 = (void *)(((uint8_t *)t69) + (uintptr_t)t70 * 1);
                                    uint64_t t72 = gm_f_ld8_ecs41ho(t71);
                                    double t73;
                                    memset(&t73, 0, sizeof t73); memcpy(&t73, ((uint8_t *)&t72), sizeof t73 < 8 ? sizeof t73 : 8);
                                    gm_l14 = t73;
                                    goto gm_lb12;
                                }
gm_lb13:;
                                void * t74 = gm_l0;
                                uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)t74) + 17));
                                if (t75) {
                                    void * t76 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t77 = gm_l12;
                                    void * t78 = (void *)(((uint8_t *)t76) + (uintptr_t)t77 * 1);
                                    uint64_t t79 = gm_f_ld4_lj8nmpt(t78);
                                    uint32_t t80 = (uint32_t)t79;
                                    float t81;
                                    memset(&t81, 0, sizeof t81); memcpy(&t81, ((uint8_t *)&t80), sizeof t81 < 4 ? sizeof t81 : 4);
                                    double t82 = (double)t81;
                                    gm_l13 = t82;
                                    void * t83 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t84 = gm_l12;
                                    void * t85 = (void *)(((uint8_t *)t83) + (uintptr_t)t84 * 1);
                                    uint64_t t86 = gm_f_ld4_lj8nmpt(t85);
                                    uint32_t t87 = (uint32_t)t86;
                                    float t88;
                                    memset(&t88, 0, sizeof t88); memcpy(&t88, ((uint8_t *)&t87), sizeof t88 < 4 ? sizeof t88 : 4);
                                    double t89 = (double)t88;
                                    gm_l14 = t89;
                                } else {
                                    uint16_t t90 = gm_l2;
                                    uint8_t t91 = ((t90 == ((uint16_t)64ULL)));
                                    if (t91) {
                                        void * t92 = gm_l0;
                                        void * t93 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t95 = gm_l12;
                                        uint64_t t96 = gm_l12;
                                        uint64_t r97; bool o98 = __builtin_add_overflow(t96, ((uint64_t)8ULL), &r97);
                                        if (o98) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 109, 33);
                                        uint64_t t99 = r97;
                                        uint64_t t100 = (uintptr_t)t95;
                                        uint64_t t101 = (uintptr_t)t99;
                                        if (t100 > t101 || t101 > (uintptr_t)t94) gm_trap_slice(t100, t101, t94, gm_srcj10g653a00lt, 109, 28);
                                        uint64_t t102 = ((uintptr_t)t99) - (uintptr_t)t95;
                                        gm_b16_8 t103;
                                        GM_ST(void *, (uint8_t *)&t103, (void *)(((uint8_t *)t93 + (uintptr_t)t95 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(t102));
                                        unsigned __int128 t104 = gm_f_get_uint_bq8c4b7(t92, t103);
                                        uint64_t t105 = (uint64_t)t104;
                                        double t106;
                                        memset(&t106, 0, sizeof t106); memcpy(&t106, ((uint8_t *)&t105), sizeof t106 < 8 ? sizeof t106 : 8);
                                        gm_l13 = t106;
                                        void * t107 = gm_l0;
                                        void * t108 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                        uint64_t t110 = gm_l12;
                                        uint64_t t111 = gm_l12;
                                        uint64_t r112; bool o113 = __builtin_add_overflow(t111, ((uint64_t)8ULL), &r112);
                                        if (o113) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 110, 33);
                                        uint64_t t114 = r112;
                                        uint64_t t115 = (uintptr_t)t110;
                                        uint64_t t116 = (uintptr_t)t114;
                                        if (t115 > t116 || t116 > (uintptr_t)t109) gm_trap_slice(t115, t116, t109, gm_srcj10g653a00lt, 110, 28);
                                        uint64_t t117 = ((uintptr_t)t114) - (uintptr_t)t110;
                                        gm_b16_8 t118;
                                        GM_ST(void *, (uint8_t *)&t118, (void *)(((uint8_t *)t108 + (uintptr_t)t110 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(t117));
                                        unsigned __int128 t119 = gm_f_get_uint_bq8c4b7(t107, t118);
                                        uint64_t t120 = (uint64_t)t119;
                                        double t121;
                                        memset(&t121, 0, sizeof t121); memcpy(&t121, ((uint8_t *)&t120), sizeof t121 < 8 ? sizeof t121 : 8);
                                        gm_l14 = t121;
                                    } else {
                                        void * t122 = gm_l0;
                                        void * t123 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t125 = gm_l12;
                                        uint64_t t126 = gm_l12;
                                        uint64_t r127; bool o128 = __builtin_add_overflow(t126, ((uint64_t)4ULL), &r127);
                                        if (o128) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 112, 37);
                                        uint64_t t129 = r127;
                                        uint64_t t130 = (uintptr_t)t125;
                                        uint64_t t131 = (uintptr_t)t129;
                                        if (t130 > t131 || t131 > (uintptr_t)t124) gm_trap_slice(t130, t131, t124, gm_srcj10g653a00lt, 112, 32);
                                        uint64_t t132 = ((uintptr_t)t129) - (uintptr_t)t125;
                                        gm_b16_8 t133;
                                        GM_ST(void *, (uint8_t *)&t133, (void *)(((uint8_t *)t123 + (uintptr_t)t125 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(t132));
                                        unsigned __int128 t134 = gm_f_get_uint_bq8c4b7(t122, t133);
                                        uint32_t t135 = (uint32_t)t134;
                                        float t136;
                                        memset(&t136, 0, sizeof t136); memcpy(&t136, ((uint8_t *)&t135), sizeof t136 < 4 ? sizeof t136 : 4);
                                        double t137 = (double)t136;
                                        gm_l13 = t137;
                                        void * t138 = gm_l0;
                                        void * t139 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                        uint64_t t141 = gm_l12;
                                        uint64_t t142 = gm_l12;
                                        uint64_t r143; bool o144 = __builtin_add_overflow(t142, ((uint64_t)4ULL), &r143);
                                        if (o144) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 113, 37);
                                        uint64_t t145 = r143;
                                        uint64_t t146 = (uintptr_t)t141;
                                        uint64_t t147 = (uintptr_t)t145;
                                        if (t146 > t147 || t147 > (uintptr_t)t140) gm_trap_slice(t146, t147, t140, gm_srcj10g653a00lt, 113, 32);
                                        uint64_t t148 = ((uintptr_t)t145) - (uintptr_t)t141;
                                        gm_b16_8 t149;
                                        GM_ST(void *, (uint8_t *)&t149, (void *)(((uint8_t *)t139 + (uintptr_t)t141 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t149 + 8, (uintptr_t)(t148));
                                        unsigned __int128 t150 = gm_f_get_uint_bq8c4b7(t138, t149);
                                        uint32_t t151 = (uint32_t)t150;
                                        float t152;
                                        memset(&t152, 0, sizeof t152); memcpy(&t152, ((uint8_t *)&t151), sizeof t152 < 4 ? sizeof t152 : 4);
                                        double t153 = (double)t152;
                                        gm_l14 = t153;
                                    }
                                }
                            }
gm_lb12:;
                            uint8_t t154 = gm_l7;
                            uint8_t t155 = ((t154 == ((uint8_t)0ULL)));
                            if (t155) {
                                double t156 = gm_l13;
                                double t157 = gm_l14;
                                double t158 = (t156 + t157);
                                gm_l15 = t158;
                            } else {
                                uint8_t t159 = gm_l7;
                                uint8_t t160 = ((t159 == ((uint8_t)1ULL)));
                                if (t160) {
                                    double t161 = gm_l13;
                                    double t162 = gm_l14;
                                    double t163 = (t161 - t162);
                                    gm_l18 = t163;
                                } else {
                                    uint8_t t164 = gm_l7;
                                    uint8_t t165 = ((t164 == ((uint8_t)2ULL)));
                                    if (t165) {
                                        double t166 = gm_l13;
                                        double t167 = gm_l14;
                                        double t168 = (t166 * t167);
                                        gm_l19 = t168;
                                    } else {
                                        double t169 = gm_l13;
                                        double t170 = gm_l14;
                                        double t171 = (t169 / t170);
                                        gm_l19 = t171;
                                    }
                                    double t172 = gm_l19;
                                    gm_l18 = t172;
                                }
                                double t173 = gm_l18;
                                gm_l15 = t173;
                            }
                            {
                                {
                                    void * t174 = gm_l0;
                                    uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)t174) + 17));
                                    if (!t175) {
                                        goto gm_lb15;
                                    }
                                    uint16_t t176 = gm_l2;
                                    uint8_t t177 = ((t176 == ((uint16_t)64ULL)));
                                    if (!t177) {
                                        goto gm_lb15;
                                    }
                                    void * t178 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                    uint64_t t179 = gm_l12;
                                    void * t180 = (void *)(((uint8_t *)t178) + (uintptr_t)t179 * 1);
                                    double t181 = gm_l15;
                                    uint64_t t182;
                                    memset(&t182, 0, sizeof t182); memcpy(&t182, ((uint8_t *)&t181), sizeof t182 < 8 ? sizeof t182 : 8);
                                    gm_f_st8_6aops52(t180, t182);
                                    goto gm_lb14;
                                }
gm_lb15:;
                                void * t183 = gm_l0;
                                uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)t183) + 17));
                                if (t184) {
                                    void * t185 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                    uint64_t t186 = gm_l12;
                                    void * t187 = (void *)(((uint8_t *)t185) + (uintptr_t)t186 * 1);
                                    double t188 = gm_l15;
                                    float t189 = (float)((double)t188);
                                    uint32_t t190;
                                    memset(&t190, 0, sizeof t190); memcpy(&t190, ((uint8_t *)&t189), sizeof t190 < 4 ? sizeof t190 : 4);
                                    uint64_t t191 = (uint64_t)t190;
                                    gm_f_st4_38u38jn(t187, t191);
                                } else {
                                    uint16_t t192 = gm_l2;
                                    uint8_t t193 = ((t192 == ((uint16_t)64ULL)));
                                    if (t193) {
                                        void * t194 = gm_l0;
                                        void * t195 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t197 = gm_l12;
                                        uint64_t t198 = gm_l12;
                                        uint64_t r199; bool o200 = __builtin_add_overflow(t198, ((uint64_t)8ULL), &r199);
                                        if (o200) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 121, 31);
                                        uint64_t t201 = r199;
                                        uint64_t t202 = (uintptr_t)t197;
                                        uint64_t t203 = (uintptr_t)t201;
                                        if (t202 > t203 || t203 > (uintptr_t)t196) gm_trap_slice(t202, t203, t196, gm_srcj10g653a00lt, 121, 24);
                                        uint64_t t204 = ((uintptr_t)t201) - (uintptr_t)t197;
                                        gm_b16_8 t205;
                                        GM_ST(void *, (uint8_t *)&t205, (void *)(((uint8_t *)t195 + (uintptr_t)t197 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t205 + 8, (uintptr_t)(t204));
                                        double t206 = gm_l15;
                                        uint64_t t207;
                                        memset(&t207, 0, sizeof t207); memcpy(&t207, ((uint8_t *)&t206), sizeof t207 < 8 ? sizeof t207 : 8);
                                        unsigned __int128 t208 = (unsigned __int128)t207;
                                        gm_f_put_uint_cddin99(t194, t205, t208);
                                    } else {
                                        void * t209 = gm_l0;
                                        void * t210 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t211 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t212 = gm_l12;
                                        uint64_t t213 = gm_l12;
                                        uint64_t r214; bool o215 = __builtin_add_overflow(t213, ((uint64_t)4ULL), &r214);
                                        if (o215) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 123, 31);
                                        uint64_t t216 = r214;
                                        uint64_t t217 = (uintptr_t)t212;
                                        uint64_t t218 = (uintptr_t)t216;
                                        if (t217 > t218 || t218 > (uintptr_t)t211) gm_trap_slice(t217, t218, t211, gm_srcj10g653a00lt, 123, 24);
                                        uint64_t t219 = ((uintptr_t)t216) - (uintptr_t)t212;
                                        gm_b16_8 t220;
                                        GM_ST(void *, (uint8_t *)&t220, (void *)(((uint8_t *)t210 + (uintptr_t)t212 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(t219));
                                        double t221 = gm_l15;
                                        float t222 = (float)((double)t221);
                                        uint32_t t223;
                                        memset(&t223, 0, sizeof t223); memcpy(&t223, ((uint8_t *)&t222), sizeof t223 < 4 ? sizeof t223 : 4);
                                        unsigned __int128 t224 = (unsigned __int128)t223;
                                        gm_f_put_uint_cddin99(t209, t220, t224);
                                    }
                                }
                            }
gm_lb14:;
                            goto gm_lb10;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 97, 5);
                    }
gm_lb10:;
                }
gm_lb9:;
                uint64_t t225 = gm_l10;
                uint64_t t226 = (uint64_t)((uint64_t)t225 + (uint64_t)((uint64_t)1ULL));
                gm_l10 = t226;
            }
        }
gm_lb7:;
    }
    {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_invalid_tag_1gif354(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_invalid_tag_1gif354 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* b */
    gm_tcmkompbl09il gm_l4; /* u */
    GM_STACK_CHECK(&F, 213u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t57euh612ligr gm_l5;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l2;
        gm_f_union_def_h8mvf4t((void *)&gm_l5, t2, GM_CONV(gm_csguankko4lmhd, t3));
    }
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l5))[24] != 0);
    if (t4) {
        memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l5), 24);
    } else {
        void * t5 = gm_l0;
        gm_tl874t2atnlh3 t6 = gm_l1;
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_s7ah1q5ah26rj));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(11));
        gm_f_trap_qh84l9d((void *)&(*(gm_t76123gfet73g *)gm_out), (void *)NULL, cx, NULL, t5, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        void * t8 = gm_l0;
        gm_tl874t2atnlh3 t9 = gm_l1;
        void * t10 = gm_l0;
        gm_t88rcucg1b7uk t11 = gm_l2;
        gm_t88rcucg1b7uk t12 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l4));
        gm_b16_8 t13 = gm_l3;
        gm_b16_8 t14 = gm_f_invalid_tag_text_f3l5hi7((void *)NULL, cx, NULL, t10, t11, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_trap_qh84l9d((void *)&(*(gm_t76123gfet73g *)gm_out), (void *)NULL, cx, NULL, t8, t9, t14);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_invalid_tag_text_f3l5hi7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_invalid_tag_text_f3l5hi7 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* tag */
    gm_b16_8 gm_l3; /* b */
    unsigned __int128 gm_l4; /* raw */
    gm_ttovhfee8mf28 gm_l5; /* info */
    gm_b16_8 gm_l6; /* text */
    GM_STACK_CHECK(&F, 498u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tg5lql6itufk7 gm_l7;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    void * t6 = gm_l0;
    gm_t88rcucg1b7uk t7 = gm_l2;
    uint64_t t8 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t9 = gm_f_us_cuv01fp(t8);
    uint64_t t10 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t11 = (uintptr_t)t9;
    if (t10 > t11 || t11 > (uintptr_t)t5) gm_trap_slice(t10, t11, t5, gm_srcj10g653a00lt, 372, 27);
    uint64_t t12 = ((uintptr_t)t9) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(t12));
    unsigned __int128 t14 = gm_f_get_int_pg7p4gc(t2, GM_CONV(gm_csguankko4lmhd, t3), t13);
    gm_l4 = t14;
    void * t15 = gm_l0;
    gm_t88rcucg1b7uk t16 = gm_l2;
    gm_tg5lql6itufk7 t17 = gm_f_int_info_ulcevdv(t15, GM_CONV(gm_csguankko4lmhd, t16));
    gm_l7 = t17;
    uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
    if (t18) {
        gm_ttovhfee8mf28 t19 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l7));
        gm_l5 = t19;
    } else {
        gm_ttovhfee8mf28 t20;
        GM_ST(uint8_t, (uint8_t *)&t20 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t20 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)0));
        GM_ST(uint32_t, ((uint8_t *)&t20 + 4), ((uint32_t)8ULL));
        gm_l5 = t20;
    }
    uint8_t t21 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
    if (t21) {
        unsigned __int128 t22 = gm_l4;
        __int128 t23;
        memset(&t23, 0, sizeof t23); memcpy(&t23, ((uint8_t *)&t22), sizeof t23 < 16 ? sizeof t23 : 16);
        gm_tpl3q6e8s9qo1 t24;
        GM_ST(__int128, ((uint8_t *)&t24 + 0), t23);
        gm_b16_8 t25 = gm_f_format_9qvncot((void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t25;
    } else {
        unsigned __int128 t26 = gm_l4;
        gm_tsn2omssg6cpf t27;
        GM_ST(unsigned __int128, ((uint8_t *)&t27 + 0), t26);
        gm_b16_8 t28 = gm_f_format_ra7pont((void *)NULL, cx, NULL, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t28;
    }
    gm_b16_8 t29 = gm_l6;
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 8));
    gm_t88rcucg1b7uk t32 = gm_l1;
    gm_b16_8 t33 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t6j6smj7qoctu t34;
    GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t29);
    GM_ST(gm_b16_8, ((uint8_t *)&t34 + 16), t33);
    gm_b16_8 t35 = gm_f_format_t9egg9a((void *)NULL, cx, NULL, &t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
    F.ret = t36;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_cmp_r2i4hv9(gm_ts6oqppjh0ba3 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_cmp_r2i4hv9 F;
    gm_ts6oqppjh0ba3 gm_l0; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 14u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    {
        {
            {
                {
                    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t11 = (uint8_t)(t10 == ((uint8_t)10ULL));
                    if (!t11) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t13 = (uint8_t)(t12 == ((uint8_t)11ULL));
                    if (!t13) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)12ULL));
                    if (!t15) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t17 = (uint8_t)(t16 == ((uint8_t)13ULL));
                    if (!t17) {
                        goto gm_lb7;
                    }
                    goto gm_lb3;
                }
gm_lb7:;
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
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 26, 40);
    }
gm_lb1:;
    uint8_t t18 = gm_l1;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_less_nbfe87l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_less_nbfe87l F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* x */
    gm_b16_8 gm_l4; /* y */
    gm_ttovhfee8mf28 gm_l5; /* info */
    unsigned __int128 gm_l6; /* a */
    unsigned __int128 gm_l7; /* c */
    gm_b16_8 gm_l8; /* elems */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    gm_b16_8 gm_l12; /* fa */
    gm_b16_8 gm_l13; /* fb */
    uint64_t gm_l16; /* k */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    gm_b16_8 gm_l20; /* xs */
    gm_b16_8 gm_l21; /* ys */
    gm_tcmkompbl09il gm_l22; /* u */
    gm_ttovhfee8mf28 gm_l23; /* info */
    uint64_t gm_l24; /* n */
    unsigned __int128 gm_l25; /* a */
    unsigned __int128 gm_l26; /* c */
    gm_t88rcucg1b7uk gm_l27; /* u */
    GM_STACK_CHECK(&F, 2926u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t1ec8br9ddkav gm_l28;
    gm_tlehlk3mrhb8h gm_l29;
    gm_tg5lql6itufk7 gm_l30;
    gm_t1ec8br9ddkav gm_l31;
    gm_t1ec8br9ddkav gm_l32;
    gm_tmc91gv7n9c0i gm_l33;
    gm_tmc91gv7n9c0i gm_l34;
    gm_t1ec8br9ddkav gm_l35;
    gm_t57euh612ligr gm_l36;
    gm_tg5lql6itufk7 gm_l37;
    gm_t1ec8br9ddkav gm_l38;
    gm_tkn42u7na3t81 gm_l39;
    {
        void * t37 = gm_l0;
        gm_t88rcucg1b7uk t38 = gm_l2;
        gm_f_kind_htv6093((void *)&gm_l29, t37, GM_CONV(gm_csguankko4lmhd, t38));
        {
            {
                {
                    {
                        {
                            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)0ULL));
                            if (!t40) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)1ULL));
                            if (!t42) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)2ULL));
                            if (!t44) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t45 = gm_l0;
                    gm_t88rcucg1b7uk t46 = gm_l2;
                    gm_tg5lql6itufk7 t47 = gm_f_int_info_ulcevdv(t45, GM_CONV(gm_csguankko4lmhd, t46));
                    gm_l30 = t47;
                    uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l30))[8] != 0);
                    if (t48) {
                        gm_ttovhfee8mf28 t49 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l30));
                        gm_l5 = t49;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)0));
                        goto gm_fdone;
                    }
                    uint8_t t50 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
                    uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
                    void * t52 = gm_l0;
                    gm_b16_8 t53 = gm_l3;
                    gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
                    unsigned __int128 t55 = gm_f_get_uint_bq8c4b7(t52, t54);
                    unsigned __int128 t56 = gm_f_num_ext_348kmbu(t50, t51, t55);
                    gm_l6 = t56;
                    uint8_t t57 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
                    uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
                    void * t59 = gm_l0;
                    gm_b16_8 t60 = gm_l4;
                    gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                    unsigned __int128 t62 = gm_f_get_uint_bq8c4b7(t59, t61);
                    unsigned __int128 t63 = gm_f_num_ext_348kmbu(t57, t58, t62);
                    gm_l7 = t63;
                    uint8_t t64 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
                    if (t64) {
                        unsigned __int128 t65 = gm_l6;
                        __int128 t66;
                        memset(&t66, 0, sizeof t66); memcpy(&t66, ((uint8_t *)&t65), sizeof t66 < 16 ? sizeof t66 : 16);
                        unsigned __int128 t67 = gm_l7;
                        __int128 t68;
                        memset(&t68, 0, sizeof t68); memcpy(&t68, ((uint8_t *)&t67), sizeof t68 < 16 ? sizeof t68 : 16);
                        uint8_t t69 = (t66 < t68);
                        GM_ST(uint8_t, (uint8_t *)&gm_l31 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l31 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l31 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&gm_l31 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l31 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l31 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l31 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l31 + 24, 0);
                        ((uint8_t *)&gm_l31)[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&gm_l31 + 8), t69);
                    } else {
                        unsigned __int128 t70 = gm_l6;
                        unsigned __int128 t71 = gm_l7;
                        uint8_t t72 = (t70 < t71);
                        GM_ST(uint8_t, (uint8_t *)&gm_l31 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l31 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l31 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&gm_l31 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l31 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l31 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l31 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l31 + 24, 0);
                        ((uint8_t *)&gm_l31)[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&gm_l31 + 8), t72);
                    }
                    memmove(((uint8_t *)&gm_l28), ((uint8_t *)&gm_l31), 32);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)3ULL));
                    if (!t74) {
                        goto gm_lb7;
                    }
                    void * t75 = gm_l0;
                    gm_t88rcucg1b7uk t76 = gm_l2;
                    gm_b16_8 t77 = gm_l3;
                    gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
                    double t79 = gm_f_get_float_grmhlm4(t75, GM_CONV(gm_csguankko4lmhd, t76), t78);
                    void * t80 = gm_l0;
                    gm_t88rcucg1b7uk t81 = gm_l2;
                    gm_b16_8 t82 = gm_l4;
                    gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&t82));
                    double t84 = gm_f_get_float_grmhlm4(t80, GM_CONV(gm_csguankko4lmhd, t81), t83);
                    uint8_t t85 = (t79 < t84);
                    GM_ST(uint8_t, (uint8_t *)&gm_l28 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l28 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l28 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l28 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l28 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l28 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l28 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l28 + 24, 0);
                    ((uint8_t *)&gm_l28)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l28 + 8), t85);
                    goto gm_lb1;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                    uint8_t t87 = (uint8_t)(t86 == ((uint8_t)4ULL));
                    if (!t87) {
                        goto gm_lb8;
                    }
                    void * t88 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t89)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t89, gm_srcj10g653a00lt, 251, 14);
                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t88) + (uintptr_t)((uint64_t)0ULL) * 1));
                    void * t91 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t92)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t92, gm_srcj10g653a00lt, 251, 21);
                    uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)t91) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t94 = (t90 < t93);
                    GM_ST(uint8_t, (uint8_t *)&gm_l28 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l28 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l28 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l28 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l28 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l28 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l28 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l28 + 24, 0);
                    ((uint8_t *)&gm_l28)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l28 + 8), t94);
                    goto gm_lb1;
                }
gm_lb8:;
                {
                    {
                        {
                            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)8ULL));
                            if (!t96) {
                                goto gm_lb11;
                            }
                            goto gm_lb10;
                        }
gm_lb11:;
                        {
                            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                            uint8_t t98 = (uint8_t)(t97 == ((uint8_t)9ULL));
                            if (!t98) {
                                goto gm_lb12;
                            }
                            goto gm_lb10;
                        }
gm_lb12:;
                        {
                            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                            uint8_t t100 = (uint8_t)(t99 == ((uint8_t)7ULL));
                            if (!t100) {
                                goto gm_lb13;
                            }
                            goto gm_lb10;
                        }
gm_lb13:;
                        {
                            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)16ULL));
                            if (!t102) {
                                goto gm_lb14;
                            }
                            goto gm_lb10;
                        }
gm_lb14:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    void * t103 = gm_l0;
                    gm_b16_8 t104 = gm_l3;
                    gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&t104));
                    uint64_t t106 = gm_f_ptr_of_b77b4c9(t103, t105);
                    void * t107 = gm_l0;
                    gm_b16_8 t108 = gm_l4;
                    gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&t108));
                    uint64_t t110 = gm_f_ptr_of_b77b4c9(t107, t109);
                    uint8_t t111 = (t106 < t110);
                    GM_ST(uint8_t, (uint8_t *)&gm_l28 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l28 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l28 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l28 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l28 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l28 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l28 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l28 + 24, 0);
                    ((uint8_t *)&gm_l28)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l28 + 8), t111);
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                    uint8_t t113 = (uint8_t)(t112 == ((uint8_t)12ULL));
                    if (!t113) {
                        goto gm_lb15;
                    }
                    gm_b16_8 t114 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                    gm_l8 = t114;
                    gm_l10 = ((uint64_t)0ULL);
                    uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    gm_l9 = t115;
                    {
                        for (;;) {
                            uint64_t t116 = gm_l10;
                            uint64_t t117 = gm_l9;
                            uint8_t t118 = (t116 < t117);
                            if (!t118) {
                                goto gm_lb16;
                            }
                            {
                                {
                                    {
                                        uint64_t t119 = gm_l10;
                                        gm_l11 = t119;
                                        void * t120 = gm_l0;
                                        gm_t88rcucg1b7uk t121 = gm_l2;
                                        gm_b16_8 t122 = gm_l3;
                                        uint64_t t123 = gm_l11;
                                        if (!((uint64_t)(t123) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj10g653a00lt, 255, 39);
                                        uint32_t t124 = (uint32_t)t123;
                                        gm_b16_8 t125 = gm_f_field_bytes_bhivr4s((void *)NULL, cx, NULL, t120, t121, t122, t124);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l12 = t125;
                                        void * t126 = gm_l0;
                                        gm_t88rcucg1b7uk t127 = gm_l2;
                                        gm_b16_8 t128 = gm_l4;
                                        uint64_t t129 = gm_l11;
                                        if (!((uint64_t)(t129) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcj10g653a00lt, 256, 39);
                                        uint32_t t130 = (uint32_t)t129;
                                        gm_b16_8 t131 = gm_f_field_bytes_bhivr4s((void *)NULL, cx, NULL, t126, t127, t128, t130);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l13 = t131;
                                        void * t132 = gm_l0;
                                        gm_tl874t2atnlh3 t133 = gm_l1;
                                        void * t134 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                        uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        uint64_t t136 = gm_l11;
                                        gm_t88rcucg1b7uk t137 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t134) + (uintptr_t)t136 * 4));
                                        gm_b16_8 t138 = gm_l12;
                                        gm_b16_8 t139 = gm_l13;
                                        gm_f_equal_e5vf82h((void *)&gm_l32, (void *)NULL, cx, NULL, t132, t133, t137, t138, t139);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t140 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
                                        if (t140) {
                                        } else {
                                            gm_t76123gfet73g t141 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l32) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t141);
                                            goto gm_fdone;
                                        }
                                        uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)&gm_l32) + 8));
                                        uint8_t t143 = (uint8_t)!t142;
                                        if (t143) {
                                            void * t144 = gm_l0;
                                            gm_tl874t2atnlh3 t145 = gm_l1;
                                            void * t146 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            uint64_t t148 = gm_l11;
                                            gm_t88rcucg1b7uk t149 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t146) + (uintptr_t)t148 * 4));
                                            gm_b16_8 t150 = gm_l12;
                                            gm_b16_8 t151 = gm_l13;
                                            gm_f_less_nbfe87l((void *)&(*(gm_t1ec8br9ddkav *)gm_out), (void *)NULL, cx, NULL, t144, t145, t149, t150, t151);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_fdone;
                                        }
                                        goto gm_lb19;
                                    }
gm_lb20:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 254, 9);
                                }
gm_lb19:;
                            }
gm_lb18:;
                            uint64_t t152 = gm_l10;
                            uint64_t t153 = (uint64_t)((uint64_t)t152 + (uint64_t)((uint64_t)1ULL));
                            gm_l10 = t153;
                        }
                    }
gm_lb16:;
                    GM_ST(uint8_t, (uint8_t *)&gm_l28 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l28 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l28 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&gm_l28 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l28 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l28 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l28 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l28 + 24, 0);
                    ((uint8_t *)&gm_l28)[0] = 0;
                    GM_ST(uint8_t, ((uint8_t *)&gm_l28 + 8), ((uint8_t)0));
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    {
                        {
                            uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                            uint8_t t155 = (uint8_t)(t154 == ((uint8_t)11ULL));
                            if (!t155) {
                                goto gm_lb23;
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                        {
                            uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                            uint8_t t157 = (uint8_t)(t156 == ((uint8_t)10ULL));
                            if (!t157) {
                                goto gm_lb24;
                            }
                            goto gm_lb22;
                        }
gm_lb24:;
                        goto gm_lb21;
                    }
gm_lb22:;
                    {
                        void * t158 = gm_l0;
                        gm_tl874t2atnlh3 t159 = gm_l1;
                        gm_t88rcucg1b7uk t160 = gm_l2;
                        gm_b16_8 t161 = gm_l3;
                        gm_f_seq_of_ifahtjs((void *)&gm_l33, (void *)NULL, cx, NULL, t158, t159, t160, t161);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t162 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
                    if (t162) {
                    } else {
                        gm_t76123gfet73g t163 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l33) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t163);
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&F.l14), (((uint8_t *)&gm_l33) + 8), 40);
                    }
                    {
                        void * t164 = gm_l0;
                        gm_tl874t2atnlh3 t165 = gm_l1;
                        gm_t88rcucg1b7uk t166 = gm_l2;
                        gm_b16_8 t167 = gm_l4;
                        gm_f_seq_of_ifahtjs((void *)&gm_l34, (void *)NULL, cx, NULL, t164, t165, t166, t167);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t168 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
                    if (t168) {
                    } else {
                        gm_t76123gfet73g t169 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l34) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t169);
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&F.l15), (((uint8_t *)&gm_l34) + 8), 40);
                    }
                    uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 16));
                    uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 16));
                    uint64_t t172 = (t170 < t171 ? t170 : t171);
                    gm_l16 = t172;
                    gm_l18 = ((uint64_t)0ULL);
                    uint64_t t173 = gm_l16;
                    uint64_t t174 = gm_f_us_cuv01fp(t173);
                    gm_l17 = t174;
                    {
                        for (;;) {
                            uint64_t t175 = gm_l18;
                            uint64_t t176 = gm_l17;
                            uint8_t t177 = (t175 < t176);
                            if (!t177) {
                                goto gm_lb25;
                            }
                            {
                                {
                                    {
                                        uint64_t t178 = gm_l18;
                                        gm_l19 = t178;
                                        void * t179 = GM_LD(void *, (((uint8_t *)&F.l14) + 24));
                                        uint64_t t180 = GM_LD(uint64_t, ((((uint8_t *)&F.l14) + 24) + 8));
                                        uint64_t t181 = gm_l19;
                                        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                        uint64_t r183; bool o184 = __builtin_mul_overflow(t181, t182, &r183);
                                        if (o184) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 266, 27);
                                        uint64_t t185 = r183;
                                        uint64_t t186 = gm_l19;
                                        uint64_t r187; bool o188 = __builtin_add_overflow(t186, ((uint64_t)1ULL), &r187);
                                        if (o188) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 266, 40);
                                        uint64_t t189 = r187;
                                        uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                        uint64_t r191; bool o192 = __builtin_mul_overflow(t189, t190, &r191);
                                        if (o192) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 266, 39);
                                        uint64_t t193 = r191;
                                        uint64_t t194 = (uintptr_t)t185;
                                        uint64_t t195 = (uintptr_t)t193;
                                        if (t194 > t195 || t195 > (uintptr_t)t180) gm_trap_slice(t194, t195, t180, gm_srcj10g653a00lt, 266, 19);
                                        uint64_t t196 = ((uintptr_t)t193) - (uintptr_t)t185;
                                        gm_b16_8 t197;
                                        GM_ST(void *, (uint8_t *)&t197, (void *)(((uint8_t *)t179 + (uintptr_t)t185 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t197 + 8, (uintptr_t)(t196));
                                        gm_l20 = t197;
                                        void * t198 = GM_LD(void *, (((uint8_t *)&F.l15) + 24));
                                        uint64_t t199 = GM_LD(uint64_t, ((((uint8_t *)&F.l15) + 24) + 8));
                                        uint64_t t200 = gm_l19;
                                        uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                        uint64_t r202; bool o203 = __builtin_mul_overflow(t200, t201, &r202);
                                        if (o203) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 267, 27);
                                        uint64_t t204 = r202;
                                        uint64_t t205 = gm_l19;
                                        uint64_t r206; bool o207 = __builtin_add_overflow(t205, ((uint64_t)1ULL), &r206);
                                        if (o207) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 267, 40);
                                        uint64_t t208 = r206;
                                        uint64_t t209 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                        uint64_t r210; bool o211 = __builtin_mul_overflow(t208, t209, &r210);
                                        if (o211) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 267, 39);
                                        uint64_t t212 = r210;
                                        uint64_t t213 = (uintptr_t)t204;
                                        uint64_t t214 = (uintptr_t)t212;
                                        if (t213 > t214 || t214 > (uintptr_t)t199) gm_trap_slice(t213, t214, t199, gm_srcj10g653a00lt, 267, 19);
                                        uint64_t t215 = ((uintptr_t)t212) - (uintptr_t)t204;
                                        gm_b16_8 t216;
                                        GM_ST(void *, (uint8_t *)&t216, (void *)(((uint8_t *)t198 + (uintptr_t)t204 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t216 + 8, (uintptr_t)(t215));
                                        gm_l21 = t216;
                                        void * t217 = gm_l0;
                                        gm_tl874t2atnlh3 t218 = gm_l1;
                                        gm_t88rcucg1b7uk t219 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l14));
                                        gm_b16_8 t220 = gm_l20;
                                        gm_b16_8 t221 = gm_l21;
                                        gm_f_equal_e5vf82h((void *)&gm_l35, (void *)NULL, cx, NULL, t217, t218, t219, t220, t221);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t222 = (uint8_t)!((((uint8_t *)&gm_l35))[0] != 0);
                                        if (t222) {
                                        } else {
                                            gm_t76123gfet73g t223 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l35) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), t223);
                                            goto gm_fdone;
                                        }
                                        uint8_t t224 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 8));
                                        uint8_t t225 = (uint8_t)!t224;
                                        if (t225) {
                                            void * t226 = gm_l0;
                                            gm_tl874t2atnlh3 t227 = gm_l1;
                                            gm_t88rcucg1b7uk t228 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l14));
                                            gm_b16_8 t229 = gm_l20;
                                            gm_b16_8 t230 = gm_l21;
                                            gm_f_less_nbfe87l((void *)&(*(gm_t1ec8br9ddkav *)gm_out), (void *)NULL, cx, NULL, t226, t227, t228, t229, t230);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_fdone;
                                        }
                                        goto gm_lb28;
                                    }
gm_lb29:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 265, 9);
                                }
gm_lb28:;
                            }
gm_lb27:;
                            uint64_t t231 = gm_l18;
                            uint64_t t232 = (uint64_t)((uint64_t)t231 + (uint64_t)((uint64_t)1ULL));
                            gm_l18 = t232;
                        }
                    }
gm_lb25:;
                    {
                        uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 16));
                        uint64_t t234 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 16));
                        uint8_t t235 = (t233 < t234);
                        GM_ST(uint8_t, (uint8_t *)&gm_l28 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l28 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l28 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&gm_l28 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l28 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l28 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l28 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l28 + 24, 0);
                        ((uint8_t *)&gm_l28)[0] = 0;
                        GM_ST(uint8_t, ((uint8_t *)&gm_l28 + 8), t235);
                    }
                    goto gm_lb1;
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t236 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                    uint8_t t237 = (uint8_t)(t236 == ((uint8_t)17ULL));
                    if (!t237) {
                        goto gm_lb30;
                    }
                    {
                        {
                            {
                                void * t238 = gm_l0;
                                gm_t88rcucg1b7uk t239 = gm_l2;
                                gm_f_union_def_h8mvf4t((void *)&gm_l36, t238, GM_CONV(gm_csguankko4lmhd, t239));
                            }
                            uint8_t t240 = (uint8_t)((((uint8_t *)&gm_l36))[24] != 0);
                            if (!t240) {
                                goto gm_lb32;
                            }
                            {
                                memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l36), 24);
                            }
                            void * t241 = gm_l0;
                            gm_t88rcucg1b7uk t242 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l22));
                            gm_tg5lql6itufk7 t243 = gm_f_int_info_ulcevdv(t241, GM_CONV(gm_csguankko4lmhd, t242));
                            gm_l37 = t243;
                            uint8_t t244 = (uint8_t)((((uint8_t *)&gm_l37))[8] != 0);
                            if (t244) {
                                gm_ttovhfee8mf28 t245 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l37));
                                gm_l23 = t245;
                            } else {
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 24, 0);
                                ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out))[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t1ec8br9ddkav *)gm_out) + 8), ((uint8_t)0));
                                goto gm_fdone;
                            }
                            void * t246 = gm_l0;
                            gm_t88rcucg1b7uk t247 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l22));
                            uint64_t t248 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t246, t247);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t249 = gm_f_us_cuv01fp(t248);
                            gm_l24 = t249;
                            void * t250 = gm_l0;
                            gm_t88rcucg1b7uk t251 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l22));
                            void * t252 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t254 = gm_l24;
                            uint64_t t255 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t256 = (uintptr_t)t254;
                            if (t255 > t256 || t256 > (uintptr_t)t253) gm_trap_slice(t255, t256, t253, gm_srcj10g653a00lt, 276, 35);
                            uint64_t t257 = ((uintptr_t)t254) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t258;
                            GM_ST(void *, (uint8_t *)&t258, (void *)(((uint8_t *)t252 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t258 + 8, (uintptr_t)(t257));
                            gm_b16_8 t259 = GM_LD(gm_b16_8, ((uint8_t *)&t258));
                            unsigned __int128 t260 = gm_f_get_int_pg7p4gc(t250, GM_CONV(gm_csguankko4lmhd, t251), t259);
                            gm_l25 = t260;
                            void * t261 = gm_l0;
                            gm_t88rcucg1b7uk t262 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l22));
                            void * t263 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t265 = gm_l24;
                            uint64_t t266 = (uintptr_t)((uint64_t)0ULL);
                            uint64_t t267 = (uintptr_t)t265;
                            if (t266 > t267 || t267 > (uintptr_t)t264) gm_trap_slice(t266, t267, t264, gm_srcj10g653a00lt, 277, 35);
                            uint64_t t268 = ((uintptr_t)t265) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t269;
                            GM_ST(void *, (uint8_t *)&t269, (void *)(((uint8_t *)t263 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t269 + 8, (uintptr_t)(t268));
                            gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&t269));
                            unsigned __int128 t271 = gm_f_get_int_pg7p4gc(t261, GM_CONV(gm_csguankko4lmhd, t262), t270);
                            gm_l26 = t271;
                            uint8_t t272 = GM_LD(uint8_t, ((uint8_t *)&gm_l23));
                            if (t272) {
                                unsigned __int128 t273 = gm_l25;
                                __int128 t274;
                                memset(&t274, 0, sizeof t274); memcpy(&t274, ((uint8_t *)&t273), sizeof t274 < 16 ? sizeof t274 : 16);
                                unsigned __int128 t275 = gm_l26;
                                __int128 t276;
                                memset(&t276, 0, sizeof t276); memcpy(&t276, ((uint8_t *)&t275), sizeof t276 < 16 ? sizeof t276 : 16);
                                uint8_t t277 = (t274 < t276);
                                GM_ST(uint8_t, (uint8_t *)&gm_l38 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l38 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l38 + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&gm_l38 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l38 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l38 + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l38 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l38 + 24, 0);
                                ((uint8_t *)&gm_l38)[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&gm_l38 + 8), t277);
                            } else {
                                unsigned __int128 t278 = gm_l25;
                                unsigned __int128 t279 = gm_l26;
                                uint8_t t280 = (t278 < t279);
                                GM_ST(uint8_t, (uint8_t *)&gm_l38 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l38 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l38 + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&gm_l38 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l38 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l38 + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l38 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l38 + 24, 0);
                                ((uint8_t *)&gm_l38)[0] = 0;
                                GM_ST(uint8_t, ((uint8_t *)&gm_l38 + 8), t280);
                            }
                            {
                                memmove(gm_out, ((uint8_t *)&gm_l38), 32);
                                goto gm_fdone;
                            }
                        }
gm_lb32:;
                    }
gm_lb31:;
                    {
                        {
                            void * t281 = gm_l0;
                            gm_t88rcucg1b7uk t282 = gm_l2;
                            gm_tkn42u7na3t81 t283 = gm_f_bits_struct_ty_22ue20s(t281, GM_CONV(gm_csguankko4lmhd, t282));
                            gm_l39 = t283;
                            uint8_t t284 = (uint8_t)((((uint8_t *)&gm_l39))[4] != 0);
                            if (!t284) {
                                goto gm_lb34;
                            }
                            gm_t88rcucg1b7uk t285 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l39));
                            gm_l27 = t285;
                            void * t286 = gm_l0;
                            gm_tl874t2atnlh3 t287 = gm_l1;
                            gm_t88rcucg1b7uk t288 = gm_l27;
                            gm_b16_8 t289 = gm_l3;
                            gm_b16_8 t290 = gm_l4;
                            gm_f_less_nbfe87l((void *)&(*(gm_t1ec8br9ddkav *)gm_out), (void *)NULL, cx, NULL, t286, t287, t288, t289, t290);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
gm_lb34:;
                    }
gm_lb33:;
                    {
                        void * t291 = gm_l0;
                        gm_tl874t2atnlh3 t292 = gm_l1;
                        void * t293 = gm_l0;
                        void * t294 = GM_LD(void *, (((uint8_t *)t293) + 8));
                        gm_t88rcucg1b7uk t295 = gm_l2;
                        gm_b16_8 t296 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t294, t295);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t297;
                        GM_ST(gm_b16_8, ((uint8_t *)&t297 + 0), t296);
                        gm_b16_8 t298 = gm_f_format_vqmfrgb((void *)NULL, cx, NULL, t297);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&t298));
                        gm_t76123gfet73g t300;
                        gm_f_trap_qh84l9d((void *)&t300, (void *)NULL, cx, NULL, t291, t292, t299);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l28 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l28 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l28 + 4, 0);
                        ((uint8_t *)&gm_l28)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l28 + 8), t300);
                    }
                    goto gm_lb1;
                }
gm_lb30:;
            }
            {
                {
                    {
                        void * t301 = gm_l0;
                        gm_tl874t2atnlh3 t302 = gm_l1;
                        void * t303 = gm_l0;
                        void * t304 = GM_LD(void *, (((uint8_t *)t303) + 8));
                        gm_t88rcucg1b7uk t305 = gm_l2;
                        gm_b16_8 t306 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t304, t305);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t307;
                        GM_ST(gm_b16_8, ((uint8_t *)&t307 + 0), t306);
                        gm_b16_8 t308 = gm_f_format_vqmfrgb((void *)NULL, cx, NULL, t307);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t309 = GM_LD(gm_b16_8, ((uint8_t *)&t308));
                        gm_t76123gfet73g t310;
                        gm_f_trap_qh84l9d((void *)&t310, (void *)NULL, cx, NULL, t301, t302, t309);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l28 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l28 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l28 + 4, 0);
                        ((uint8_t *)&gm_l28)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l28 + 8), t310);
                    }
                    goto gm_lb1;
                }
gm_lb35:;
                gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 243, 89);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l28), 32);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_op_sym_6olbepb(gm_ts6oqppjh0ba3 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_op_sym_6olbepb F;
    gm_ts6oqppjh0ba3 gm_l0; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 318u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    {
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19;
            GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sajhum9b4nr96));
            GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(1));
            gm_l1 = t19;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)1ULL));
            if (!t21) {
                goto gm_lb3;
            }
            gm_b16_8 t22;
            GM_ST(void *, (uint8_t *)&t22, (void *)(gm_skolmnfc0ccbd));
            GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(1));
            gm_l1 = t22;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)2ULL));
            if (!t24) {
                goto gm_lb4;
            }
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_s6s96daqmhcs9));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(1));
            gm_l1 = t25;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)3ULL));
            if (!t27) {
                goto gm_lb5;
            }
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_si62ejtp0vbct));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(2));
            gm_l1 = t28;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)4ULL));
            if (!t30) {
                goto gm_lb6;
            }
            gm_b16_8 t31;
            GM_ST(void *, (uint8_t *)&t31, (void *)(gm_st3ja0nqi37bv));
            GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(1));
            gm_l1 = t31;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)5ULL));
            if (!t33) {
                goto gm_lb7;
            }
            gm_b16_8 t34;
            GM_ST(void *, (uint8_t *)&t34, (void *)(gm_siamquc19uikr));
            GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(1));
            gm_l1 = t34;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)6ULL));
            if (!t36) {
                goto gm_lb8;
            }
            gm_b16_8 t37;
            GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s9hi985r6f61m));
            GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(2));
            gm_l1 = t37;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)7ULL));
            if (!t39) {
                goto gm_lb9;
            }
            gm_b16_8 t40;
            GM_ST(void *, (uint8_t *)&t40, (void *)(gm_smerqm8g793l6));
            GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(1));
            gm_l1 = t40;
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)8ULL));
            if (!t42) {
                goto gm_lb10;
            }
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s2u5posfkbgnq));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(1));
            gm_l1 = t43;
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)9ULL));
            if (!t45) {
                goto gm_lb11;
            }
            gm_b16_8 t46;
            GM_ST(void *, (uint8_t *)&t46, (void *)(gm_sa831sfid0hf3));
            GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(1));
            gm_l1 = t46;
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)10ULL));
            if (!t48) {
                goto gm_lb12;
            }
            gm_b16_8 t49;
            GM_ST(void *, (uint8_t *)&t49, (void *)(gm_s1f440st4mnkp));
            GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(1));
            gm_l1 = t49;
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)11ULL));
            if (!t51) {
                goto gm_lb13;
            }
            gm_b16_8 t52;
            GM_ST(void *, (uint8_t *)&t52, (void *)(gm_s4g3cajt15dmi));
            GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(2));
            gm_l1 = t52;
            goto gm_lb1;
        }
gm_lb13:;
        {
            uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)12ULL));
            if (!t54) {
                goto gm_lb14;
            }
            gm_b16_8 t55;
            GM_ST(void *, (uint8_t *)&t55, (void *)(gm_sm5be4659ulci));
            GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(1));
            gm_l1 = t55;
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)13ULL));
            if (!t57) {
                goto gm_lb15;
            }
            gm_b16_8 t58;
            GM_ST(void *, (uint8_t *)&t58, (void *)(gm_s02ru83e3fffc));
            GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(2));
            gm_l1 = t58;
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 9, 42);
    }
gm_lb1:;
    gm_b16_8 t59 = gm_l1;
    F.ret = t59;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_seq_of_ifahtjs(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_seq_of_ifahtjs F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* b */
    uint64_t gm_l4; /* n */
    gm_t88rcucg1b7uk gm_l5; /* elem */
    gm_t88rcucg1b7uk gm_l6; /* elem */
    uint64_t gm_l7; /* esz */
    gm_t2lqu8jsj511d gm_l8; /* sp */
    uint64_t gm_l9; /* total */
    gm_b16_8 gm_l11; /* data */
    GM_STACK_CHECK(&F, 984u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tmc91gv7n9c0i gm_l12;
    gm_tlehlk3mrhb8h gm_l13;
    gm_t934k1j7u70ct gm_l14;
    {
        void * t8 = gm_l0;
        gm_t88rcucg1b7uk t9 = gm_l2;
        gm_f_kind_htv6093((void *)&gm_l13, t8, GM_CONV(gm_csguankko4lmhd, t9));
    }
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)11ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
            gm_l4 = t12;
            gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l13) + 8) + 8));
            gm_l5 = t13;
            {
                gm_t88rcucg1b7uk t14 = gm_l5;
                void * t15 = gm_l0;
                gm_t88rcucg1b7uk t16 = gm_l5;
                uint64_t t17 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t15, t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t18 = gm_f_us_cuv01fp(t17);
                uint64_t t19 = gm_l4;
                gm_b16_8 t20 = gm_l3;
                gm_t2jeg3bg7sfqa t21;
                GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t21 + 0), t14);
                GM_ST(uint64_t, ((uint8_t *)&t21 + 8), t18);
                GM_ST(uint64_t, ((uint8_t *)&t21 + 16), t19);
                GM_ST(gm_b16_8, ((uint8_t *)&t21 + 24), t20);
                GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                ((uint8_t *)&gm_l12)[0] = 0;
                GM_ST(gm_t2jeg3bg7sfqa, ((uint8_t *)&gm_l12 + 8), t21);
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)10ULL));
            if (!t23) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l13) + 8) + 4));
            gm_l6 = t24;
            void * t25 = gm_l0;
            gm_t88rcucg1b7uk t26 = gm_l6;
            uint64_t t27 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t27;
            void * t28 = gm_l0;
            gm_b16_8 t29 = gm_l3;
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
            gm_t2lqu8jsj511d t31 = gm_f_slice_parts_1se5hu4(t28, t30);
            gm_l8 = t31;
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint64_t t33 = gm_l7;
            uint64_t t34 = (uint64_t)((uint64_t)t32 * (uint64_t)t33);
            gm_l9 = t34;
            {
                {
                    uint64_t t35 = gm_l7;
                    uint8_t t36 = (!(t35 == ((uint64_t)0ULL)));
                    if (!t36) {
                        goto gm_lb5;
                    }
                    uint64_t t37 = gm_l9;
                    uint64_t t38 = gm_l7;
                    if (t38 == 0) gm_trap("division by zero", gm_srcj10g653a00lt, 234, 29);
                    uint64_t t39 = (uint64_t)(t37 / t38);
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t41 = (!(t39 == t40));
                    if (!t41) {
                        goto gm_lb5;
                    }
                    {
                        void * t42 = gm_l0;
                        gm_tl874t2atnlh3 t43 = gm_l1;
                        gm_b16_8 t44;
                        GM_ST(void *, (uint8_t *)&t44, (void *)(gm_sqp26euqk4rkd));
                        GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(15));
                        gm_t76123gfet73g t45;
                        gm_f_trap_qh84l9d((void *)&t45, (void *)NULL, cx, NULL, t42, t43, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 40, 0);
                        ((uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 8), t45);
                        goto gm_fdone;
                    }
                }
gm_lb5:;
            }
gm_lb4:;
            uint64_t t46 = gm_l9;
            uint8_t t47 = ((t46 == ((uint64_t)0ULL)));
            if (t47) {
                gm_t88rcucg1b7uk t48 = gm_l6;
                uint64_t t49 = gm_l7;
                uint64_t t50 = gm_f_us_cuv01fp(t49);
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                gm_b16_8 t52 = gm_f_empty_slice_ijtp9lo();
                gm_t2jeg3bg7sfqa t53;
                GM_ST(uint32_t, (uint8_t *)&t53 + 4, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t53 + 0), t48);
                GM_ST(uint64_t, ((uint8_t *)&t53 + 8), t50);
                GM_ST(uint64_t, ((uint8_t *)&t53 + 16), t51);
                GM_ST(gm_b16_8, ((uint8_t *)&t53 + 24), t52);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out))[0] = 0;
                GM_ST(gm_t2jeg3bg7sfqa, ((uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 8), t53);
                goto gm_fdone;
            }
            {
                void * t54 = gm_l0;
                void * t55 = (void *)(((uint8_t *)t54) + 112);
                uint64_t t56 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
                uint64_t t57 = gm_l9;
                gm_f_read_u6r4vns((void *)&gm_l14, t55, t56, t57, ((uint64_t)1ULL));
            }
            uint8_t t58 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
            if (t58) {
                gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
                gm_l11 = t59;
            } else {
                {
                    memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l14) + 8), 40);
                }
                {
                    void * t60 = gm_l0;
                    gm_tl874t2atnlh3 t61 = gm_l1;
                    gm_t76123gfet73g t62;
                    gm_f_mem_trap_ecogko0((void *)&t62, (void *)NULL, cx, NULL, t60, t61, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l10)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 40, 0);
                    ((uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out))[0] = 1;
                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tmc91gv7n9c0i *)gm_out) + 8), t62);
                    goto gm_fdone;
                }
            }
            {
                gm_t88rcucg1b7uk t63 = gm_l6;
                uint64_t t64 = gm_l7;
                uint64_t t65 = gm_f_us_cuv01fp(t64);
                uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                gm_b16_8 t67 = gm_l11;
                gm_t2jeg3bg7sfqa t68;
                GM_ST(uint32_t, (uint8_t *)&t68 + 4, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t68 + 0), t63);
                GM_ST(uint64_t, ((uint8_t *)&t68 + 8), t65);
                GM_ST(uint64_t, ((uint8_t *)&t68 + 16), t66);
                GM_ST(gm_b16_8, ((uint8_t *)&t68 + 24), t67);
                GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                ((uint8_t *)&gm_l12)[0] = 0;
                GM_ST(gm_t2jeg3bg7sfqa, ((uint8_t *)&gm_l12 + 8), t68);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            {
                void * t69 = gm_l0;
                gm_tl874t2atnlh3 t70 = gm_l1;
                void * t71 = gm_l0;
                void * t72 = GM_LD(void *, (((uint8_t *)t71) + 8));
                gm_t88rcucg1b7uk t73 = gm_l2;
                gm_b16_8 t74 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t72, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t75;
                GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t74);
                gm_b16_8 t76 = gm_f_format_b946o7j((void *)NULL, cx, NULL, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
                gm_t76123gfet73g t78;
                gm_f_trap_qh84l9d((void *)&t78, (void *)NULL, cx, NULL, t69, t70, t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l12 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l12 + 40, 0);
                ((uint8_t *)&gm_l12)[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l12 + 8), t78);
            }
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 228, 89);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l12), 48);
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
__attribute__((aligned(4))) void gm_f_unop_qamfooj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_b16_8 a5) {
    struct gm_fr_unop_qamfooj F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t9qkh0rsooc8d gm_l2; /* op */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_b16_8 gm_l4; /* b */
    gm_b16_8 gm_l5; /* dst */
    uint64_t gm_l6; /* n */
    gm_t88rcucg1b7uk gm_l7; /* elem */
    uint64_t gm_l8; /* esz */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    gm_ttovhfee8mf28 gm_l12; /* info */
    unsigned __int128 gm_l13; /* v */
    __int128 gm_l14; /* x */
    uint64_t gm_l15; /* n */
    gm_t88rcucg1b7uk gm_l16; /* elem */
    uint64_t gm_l17; /* esz */
    uint8_t gm_l18; /* is_mask */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* i */
    gm_b16_8 gm_l22; /* lane */
    gm_b16_8 gm_l23; /* ds */
    gm_t88rcucg1b7uk gm_l24; /* u */
    gm_ttovhfee8mf28 gm_l25; /* info */
    GM_STACK_CHECK(&F, 2660u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tcfa6l7reoosn gm_l26;
    uint8_t gm_l27;
    gm_tlehlk3mrhb8h gm_l28;
    gm_tlehlk3mrhb8h gm_l29;
    gm_tcfa6l7reoosn gm_l30;
    gm_tg5lql6itufk7 gm_l31;
    gm_tcfa6l7reoosn gm_l32;
    gm_tcfa6l7reoosn gm_l33;
    gm_tcfa6l7reoosn gm_l34;
    gm_tcfa6l7reoosn gm_l35;
    gm_tlehlk3mrhb8h gm_l36;
    uint8_t gm_l37;
    gm_tcfa6l7reoosn gm_l38;
    gm_tkn42u7na3t81 gm_l39;
    gm_tg5lql6itufk7 gm_l40;
    {
        {
            {
                {
                    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)2ULL));
                    if (!t23) {
                        goto gm_lb2;
                    }
                    void * t24 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t25, gm_srcj10g653a00lt, 131, 15);
                    void * t26 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t27, gm_srcj10g653a00lt, 131, 27);
                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t29 = ((t28 == ((uint8_t)0ULL)));
                    if (t29) {
                        gm_l27 = ((uint8_t)1ULL);
                    } else {
                        gm_l27 = ((uint8_t)0ULL);
                    }
                    uint8_t t30 = gm_l27;
                    GM_ST(uint8_t, (((uint8_t *)t24) + (uintptr_t)((uint64_t)0ULL) * 1), t30);
                    GM_ST(uint8_t, (uint8_t *)&gm_l26 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l26 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l26 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l26 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l26 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l26 + 24, 0);
                    ((uint8_t *)&gm_l26)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l26 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)0ULL));
                    if (!t32) {
                        goto gm_lb3;
                    }
                    {
                        {
                            {
                                void * t33 = gm_l0;
                                gm_t88rcucg1b7uk t34 = gm_l3;
                                gm_f_kind_htv6093((void *)&gm_l28, t33, GM_CONV(gm_csguankko4lmhd, t34));
                            }
                            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)3ULL));
                            if (!t36) {
                                goto gm_lb5;
                            }
                            void * t37 = gm_l0;
                            gm_t88rcucg1b7uk t38 = gm_l3;
                            void * t39 = gm_l0;
                            gm_t88rcucg1b7uk t40 = gm_l3;
                            gm_b16_8 t41 = gm_l4;
                            double t42 = gm_f_get_float_grmhlm4(t39, GM_CONV(gm_csguankko4lmhd, t40), t41);
                            double t43 = -t42;
                            gm_b16_8 t44 = gm_l5;
                            gm_f_put_float_fiad72d(t37, GM_CONV(gm_csguankko4lmhd, t38), t43, t44);
                            {
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                        }
gm_lb5:;
                    }
gm_lb4:;
                    {
                        {
                            {
                                void * t45 = gm_l0;
                                gm_t88rcucg1b7uk t46 = gm_l3;
                                gm_f_kind_htv6093((void *)&gm_l29, t45, GM_CONV(gm_csguankko4lmhd, t46));
                            }
                            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)11ULL));
                            if (!t48) {
                                goto gm_lb7;
                            }
                            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                            gm_l6 = t49;
                            gm_t88rcucg1b7uk t50 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l29) + 8) + 8));
                            gm_l7 = t50;
                            void * t51 = gm_l0;
                            gm_t88rcucg1b7uk t52 = gm_l7;
                            uint64_t t53 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t51, t52);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t54 = gm_f_us_cuv01fp(t53);
                            gm_l8 = t54;
                            gm_l10 = ((uint64_t)0ULL);
                            uint64_t t55 = gm_l6;
                            uint64_t t56 = gm_f_us_cuv01fp(t55);
                            gm_l9 = t56;
                            {
                                for (;;) {
                                    uint64_t t57 = gm_l10;
                                    uint64_t t58 = gm_l9;
                                    uint8_t t59 = (t57 < t58);
                                    if (!t59) {
                                        goto gm_lb8;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t60 = gm_l10;
                                                gm_l11 = t60;
                                                void * t61 = gm_l0;
                                                gm_tl874t2atnlh3 t62 = gm_l1;
                                                gm_t9qkh0rsooc8d t63 = gm_l2;
                                                gm_t88rcucg1b7uk t64 = gm_l7;
                                                void * t65 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                uint64_t t67 = gm_l11;
                                                uint64_t t68 = gm_l8;
                                                uint64_t r69; bool o70 = __builtin_mul_overflow(t67, t68, &r69);
                                                if (o70) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 139, 62);
                                                uint64_t t71 = r69;
                                                uint64_t t72 = gm_l11;
                                                uint64_t r73; bool o74 = __builtin_add_overflow(t72, ((uint64_t)1ULL), &r73);
                                                if (o74) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 139, 72);
                                                uint64_t t75 = r73;
                                                uint64_t t76 = gm_l8;
                                                uint64_t r77; bool o78 = __builtin_mul_overflow(t75, t76, &r77);
                                                if (o78) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 139, 71);
                                                uint64_t t79 = r77;
                                                uint64_t t80 = (uintptr_t)t71;
                                                uint64_t t81 = (uintptr_t)t79;
                                                if (t80 > t81 || t81 > (uintptr_t)t66) gm_trap_slice(t80, t81, t66, gm_srcj10g653a00lt, 139, 60);
                                                uint64_t t82 = ((uintptr_t)t79) - (uintptr_t)t71;
                                                gm_b16_8 t83;
                                                GM_ST(void *, (uint8_t *)&t83, (void *)(((uint8_t *)t65 + (uintptr_t)t71 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(t82));
                                                void * t84 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                                uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                                uint64_t t86 = gm_l11;
                                                uint64_t t87 = gm_l8;
                                                uint64_t r88; bool o89 = __builtin_mul_overflow(t86, t87, &r88);
                                                if (o89) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 139, 91);
                                                uint64_t t90 = r88;
                                                uint64_t t91 = gm_l11;
                                                uint64_t r92; bool o93 = __builtin_add_overflow(t91, ((uint64_t)1ULL), &r92);
                                                if (o93) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 139, 101);
                                                uint64_t t94 = r92;
                                                uint64_t t95 = gm_l8;
                                                uint64_t r96; bool o97 = __builtin_mul_overflow(t94, t95, &r96);
                                                if (o97) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 139, 100);
                                                uint64_t t98 = r96;
                                                uint64_t t99 = (uintptr_t)t90;
                                                uint64_t t100 = (uintptr_t)t98;
                                                if (t99 > t100 || t100 > (uintptr_t)t85) gm_trap_slice(t99, t100, t85, gm_srcj10g653a00lt, 139, 87);
                                                uint64_t t101 = ((uintptr_t)t98) - (uintptr_t)t90;
                                                gm_b16_8 t102;
                                                GM_ST(void *, (uint8_t *)&t102, (void *)(((uint8_t *)t84 + (uintptr_t)t90 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t102 + 8, (uintptr_t)(t101));
                                                gm_f_unop_qamfooj((void *)&gm_l30, (void *)NULL, cx, NULL, t61, t62, t63, t64, t83, t102);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t103 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                                                if (t103) {
                                                } else {
                                                    gm_t76123gfet73g t104 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l30) + 8));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t104);
                                                    goto gm_fdone;
                                                }
                                                goto gm_lb11;
                                            }
gm_lb12:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 139, 13);
                                        }
gm_lb11:;
                                    }
gm_lb10:;
                                    uint64_t t105 = gm_l10;
                                    uint64_t t106 = (uint64_t)((uint64_t)t105 + (uint64_t)((uint64_t)1ULL));
                                    gm_l10 = t106;
                                }
                            }
gm_lb8:;
                            {
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                        }
gm_lb7:;
                    }
gm_lb6:;
                    void * t107 = gm_l0;
                    gm_t88rcucg1b7uk t108 = gm_l3;
                    gm_tg5lql6itufk7 t109 = gm_f_int_info_ulcevdv(t107, GM_CONV(gm_csguankko4lmhd, t108));
                    gm_l31 = t109;
                    uint8_t t110 = (uint8_t)((((uint8_t *)&gm_l31))[8] != 0);
                    if (t110) {
                        gm_ttovhfee8mf28 t111 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l31));
                        gm_l12 = t111;
                    } else {
                        void * t112 = gm_l0;
                        gm_tl874t2atnlh3 t113 = gm_l1;
                        void * t114 = gm_l0;
                        void * t115 = GM_LD(void *, (((uint8_t *)t114) + 8));
                        gm_t88rcucg1b7uk t116 = gm_l3;
                        gm_b16_8 t117 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t115, t116);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t118;
                        GM_ST(gm_b16_8, ((uint8_t *)&t118 + 0), t117);
                        gm_b16_8 t119 = gm_f_format_vno937p((void *)NULL, cx, NULL, t118);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
                        gm_t76123gfet73g t121;
                        gm_f_trap_qh84l9d((void *)&t121, (void *)NULL, cx, NULL, t112, t113, t120);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t121);
                        goto gm_fdone;
                    }
                    void * t122 = gm_l0;
                    gm_t88rcucg1b7uk t123 = gm_l3;
                    gm_b16_8 t124 = gm_l4;
                    unsigned __int128 t125 = gm_f_get_int_pg7p4gc(t122, GM_CONV(gm_csguankko4lmhd, t123), t124);
                    gm_l13 = t125;
                    uint8_t t126 = GM_LD(uint8_t, ((uint8_t *)&gm_l12));
                    if (t126) {
                        unsigned __int128 t127 = gm_l13;
                        __int128 t128;
                        memset(&t128, 0, sizeof t128); memcpy(&t128, ((uint8_t *)&t127), sizeof t128 < 16 ? sizeof t128 : 16);
                        gm_l14 = t128;
                        __int128 t129 = gm_l14;
                        uint32_t t130 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
                        __int128 t131 = gm_f_int_lo_i8jbm6e(t130);
                        uint8_t t132 = ((t129 == t131));
                        if (t132) {
                            {
                                void * t133 = gm_l0;
                                gm_tl874t2atnlh3 t134 = gm_l1;
                                gm_b16_8 t135;
                                GM_ST(void *, (uint8_t *)&t135, (void *)(gm_skolmnfc0ccbd));
                                GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(1));
                                gm_f_checked_overflow_ma1bm1g((void *)&gm_l33, (void *)NULL, cx, NULL, t133, t134, t135);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t136 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
                            if (t136) {
                            } else {
                                gm_t76123gfet73g t137 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l33) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t137);
                                goto gm_fdone;
                            }
                            void * t138 = gm_l0;
                            gm_b16_8 t139 = gm_l5;
                            unsigned __int128 t140 = gm_l13;
                            gm_f_put_uint_cddin99(t138, t139, t140);
                            {
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                        }
                        void * t141 = gm_l0;
                        gm_b16_8 t142 = gm_l5;
                        __int128 t143 = gm_l14;
                        if (t143 == ((__int128)(((unsigned __int128)9223372036854775808u << 64) | 0u))) gm_trap("integer overflow in `-`", gm_srcj10g653a00lt, 151, 30);
                        __int128 t144 = (__int128)((unsigned __int128)0 - (unsigned __int128)t143);
                        unsigned __int128 t145;
                        memset(&t145, 0, sizeof t145); memcpy(&t145, ((uint8_t *)&t144), sizeof t145 < 16 ? sizeof t145 : 16);
                        gm_f_put_uint_cddin99(t141, t142, t145);
                        GM_ST(uint8_t, (uint8_t *)&gm_l32 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l32 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l32 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l32 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l32 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l32 + 24, 0);
                        ((uint8_t *)&gm_l32)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l32 + 8), GM_ZERO(gm_b0_1));
                    } else {
                        unsigned __int128 t146 = gm_l13;
                        uint8_t t147 = ((t146 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                        if (t147) {
                            gm_b16_8 t148 = gm_l5;
                            gm_f_fill_abmf5g5(t148, ((uint8_t)0ULL));
                            GM_ST(uint8_t, (uint8_t *)&gm_l34 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l34 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l34 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l34 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l34 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&gm_l34 + 24, 0);
                            ((uint8_t *)&gm_l34)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l34 + 8), GM_ZERO(gm_b0_1));
                        } else {
                            {
                                void * t149 = gm_l0;
                                gm_tl874t2atnlh3 t150 = gm_l1;
                                gm_b16_8 t151;
                                GM_ST(void *, (uint8_t *)&t151, (void *)(gm_skolmnfc0ccbd));
                                GM_ST(uintptr_t, (uint8_t *)&t151 + 8, (uintptr_t)(1));
                                gm_f_checked_overflow_ma1bm1g((void *)&gm_l35, (void *)NULL, cx, NULL, t149, t150, t151);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t152 = (uint8_t)!((((uint8_t *)&gm_l35))[0] != 0);
                            if (t152) {
                            } else {
                                gm_t76123gfet73g t153 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l35) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t153);
                                goto gm_fdone;
                            }
                            void * t154 = gm_l0;
                            gm_b16_8 t155 = gm_l5;
                            uint32_t t156 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
                            unsigned __int128 t157 = gm_l13;
                            unsigned __int128 t158 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t157);
                            unsigned __int128 t159 = gm_f_num_ext_348kmbu(((uint8_t)0), t156, t158);
                            gm_f_put_uint_cddin99(t154, t155, t159);
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l34 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l34 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l34 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l34 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l34 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l34 + 24, 0);
                                ((uint8_t *)&gm_l34)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l34 + 8), GM_ZERO(gm_b0_1));
                            }
                        }
                        memmove(((uint8_t *)&gm_l32), ((uint8_t *)&gm_l34), 32);
                    }
                    memmove(((uint8_t *)&gm_l26), ((uint8_t *)&gm_l32), 32);
                    goto gm_lb1;
                }
gm_lb3:;
            }
            {
                {
                    uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t161 = (uint8_t)(t160 == ((uint8_t)1ULL));
                    if (!t161) {
                        goto gm_lb13;
                    }
                    {
                        {
                            {
                                void * t162 = gm_l0;
                                gm_t88rcucg1b7uk t163 = gm_l3;
                                gm_f_kind_htv6093((void *)&gm_l36, t162, GM_CONV(gm_csguankko4lmhd, t163));
                            }
                            uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                            uint8_t t165 = (uint8_t)(t164 == ((uint8_t)11ULL));
                            if (!t165) {
                                goto gm_lb15;
                            }
                            uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                            gm_l15 = t166;
                            gm_t88rcucg1b7uk t167 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l36) + 8) + 8));
                            gm_l16 = t167;
                            void * t168 = gm_l0;
                            gm_t88rcucg1b7uk t169 = gm_l16;
                            uint64_t t170 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t168, t169);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t171 = gm_f_us_cuv01fp(t170);
                            gm_l17 = t171;
                            {
                                void * t172 = gm_l0;
                                gm_t88rcucg1b7uk t173 = gm_l16;
                                gm_tlehlk3mrhb8h t174;
                                gm_f_kind_htv6093((void *)&t174, t172, GM_CONV(gm_csguankko4lmhd, t173));
                                uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)&t174) + 0));
                                uint8_t t176 = (uint8_t)((t175 == ((uint8_t)4ULL)));
                                gm_tlehlk3mrhb8h t177;
                                memset(&t177, 0, sizeof t177);
                                GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)4ULL));
                                gm_l18 = t176;
                            }
                            gm_l20 = ((uint64_t)0ULL);
                            uint64_t t178 = gm_l15;
                            uint64_t t179 = gm_f_us_cuv01fp(t178);
                            gm_l19 = t179;
                            {
                                for (;;) {
                                    uint64_t t180 = gm_l20;
                                    uint64_t t181 = gm_l19;
                                    uint8_t t182 = (t180 < t181);
                                    if (!t182) {
                                        goto gm_lb16;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t183 = gm_l20;
                                                gm_l21 = t183;
                                                void * t184 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                uint64_t t186 = gm_l21;
                                                uint64_t t187 = gm_l17;
                                                uint64_t r188; bool o189 = __builtin_mul_overflow(t186, t187, &r188);
                                                if (o189) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 164, 27);
                                                uint64_t t190 = r188;
                                                uint64_t t191 = gm_l21;
                                                uint64_t r192; bool o193 = __builtin_add_overflow(t191, ((uint64_t)1ULL), &r192);
                                                if (o193) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 164, 37);
                                                uint64_t t194 = r192;
                                                uint64_t t195 = gm_l17;
                                                uint64_t r196; bool o197 = __builtin_mul_overflow(t194, t195, &r196);
                                                if (o197) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 164, 36);
                                                uint64_t t198 = r196;
                                                uint64_t t199 = (uintptr_t)t190;
                                                uint64_t t200 = (uintptr_t)t198;
                                                if (t199 > t200 || t200 > (uintptr_t)t185) gm_trap_slice(t199, t200, t185, gm_srcj10g653a00lt, 164, 25);
                                                uint64_t t201 = ((uintptr_t)t198) - (uintptr_t)t190;
                                                gm_b16_8 t202;
                                                GM_ST(void *, (uint8_t *)&t202, (void *)(((uint8_t *)t184 + (uintptr_t)t190 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(t201));
                                                gm_l22 = t202;
                                                void * t203 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                                uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                                uint64_t t205 = gm_l21;
                                                uint64_t t206 = gm_l17;
                                                uint64_t r207; bool o208 = __builtin_mul_overflow(t205, t206, &r207);
                                                if (o208) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 165, 27);
                                                uint64_t t209 = r207;
                                                uint64_t t210 = gm_l21;
                                                uint64_t r211; bool o212 = __builtin_add_overflow(t210, ((uint64_t)1ULL), &r211);
                                                if (o212) gm_trap("integer overflow in `+`", gm_srcj10g653a00lt, 165, 37);
                                                uint64_t t213 = r211;
                                                uint64_t t214 = gm_l17;
                                                uint64_t r215; bool o216 = __builtin_mul_overflow(t213, t214, &r215);
                                                if (o216) gm_trap("integer overflow in `*`", gm_srcj10g653a00lt, 165, 36);
                                                uint64_t t217 = r215;
                                                uint64_t t218 = (uintptr_t)t209;
                                                uint64_t t219 = (uintptr_t)t217;
                                                if (t218 > t219 || t219 > (uintptr_t)t204) gm_trap_slice(t218, t219, t204, gm_srcj10g653a00lt, 165, 23);
                                                uint64_t t220 = ((uintptr_t)t217) - (uintptr_t)t209;
                                                gm_b16_8 t221;
                                                GM_ST(void *, (uint8_t *)&t221, (void *)(((uint8_t *)t203 + (uintptr_t)t209 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(t220));
                                                gm_l23 = t221;
                                                uint8_t t222 = gm_l18;
                                                if (t222) {
                                                    void * t223 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                    uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t224)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t224, gm_srcj10g653a00lt, 167, 21);
                                                    void * t225 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t226, gm_srcj10g653a00lt, 167, 32);
                                                    uint8_t t227 = GM_LD(uint8_t, (((uint8_t *)t225) + (uintptr_t)((uint64_t)0ULL) * 1));
                                                    uint8_t t228 = ((t227 == ((uint8_t)0ULL)));
                                                    if (t228) {
                                                        gm_l37 = ((uint8_t)1ULL);
                                                    } else {
                                                        gm_l37 = ((uint8_t)0ULL);
                                                    }
                                                    uint8_t t229 = gm_l37;
                                                    GM_ST(uint8_t, (((uint8_t *)t223) + (uintptr_t)((uint64_t)0ULL) * 1), t229);
                                                } else {
                                                    void * t230 = gm_l0;
                                                    gm_tl874t2atnlh3 t231 = gm_l1;
                                                    gm_t9qkh0rsooc8d t232 = gm_l2;
                                                    gm_t88rcucg1b7uk t233 = gm_l16;
                                                    gm_b16_8 t234 = gm_l22;
                                                    gm_b16_8 t235 = gm_l23;
                                                    gm_f_unop_qamfooj((void *)&gm_l38, (void *)NULL, cx, NULL, t230, t231, t232, t233, t234, t235);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint8_t t236 = (uint8_t)!((((uint8_t *)&gm_l38))[0] != 0);
                                                    if (t236) {
                                                    } else {
                                                        gm_t76123gfet73g t237 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l38) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t237);
                                                        goto gm_fdone;
                                                    }
                                                }
                                                goto gm_lb19;
                                            }
gm_lb20:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 163, 13);
                                        }
gm_lb19:;
                                    }
gm_lb18:;
                                    uint64_t t238 = gm_l20;
                                    uint64_t t239 = (uint64_t)((uint64_t)t238 + (uint64_t)((uint64_t)1ULL));
                                    gm_l20 = t239;
                                }
                            }
gm_lb16:;
                            {
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                        }
gm_lb15:;
                    }
gm_lb14:;
                    void * t240 = gm_l0;
                    gm_t88rcucg1b7uk t241 = gm_l3;
                    gm_tkn42u7na3t81 t242 = gm_f_bits_struct_ty_22ue20s(t240, GM_CONV(gm_csguankko4lmhd, t241));
                    gm_l39 = t242;
                    uint8_t t243 = (uint8_t)((((uint8_t *)&gm_l39))[4] != 0);
                    if (t243) {
                        gm_t88rcucg1b7uk t244 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l39));
                        gm_l24 = t244;
                    } else {
                        gm_t88rcucg1b7uk t245 = gm_l3;
                        gm_l24 = t245;
                    }
                    void * t246 = gm_l0;
                    gm_t88rcucg1b7uk t247 = gm_l24;
                    gm_tg5lql6itufk7 t248 = gm_f_int_info_ulcevdv(t246, GM_CONV(gm_csguankko4lmhd, t247));
                    gm_l40 = t248;
                    uint8_t t249 = (uint8_t)((((uint8_t *)&gm_l40))[8] != 0);
                    if (t249) {
                        gm_ttovhfee8mf28 t250 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l40));
                        gm_l25 = t250;
                    } else {
                        void * t251 = gm_l0;
                        gm_tl874t2atnlh3 t252 = gm_l1;
                        void * t253 = gm_l0;
                        void * t254 = GM_LD(void *, (((uint8_t *)t253) + 8));
                        gm_t88rcucg1b7uk t255 = gm_l24;
                        gm_b16_8 t256 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t254, t255);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t257;
                        GM_ST(gm_b16_8, ((uint8_t *)&t257 + 0), t256);
                        gm_b16_8 t258 = gm_f_format_gd3p27d((void *)NULL, cx, NULL, t257);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t259 = GM_LD(gm_b16_8, ((uint8_t *)&t258));
                        gm_t76123gfet73g t260;
                        gm_f_trap_qh84l9d((void *)&t260, (void *)NULL, cx, NULL, t251, t252, t259);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t260);
                        goto gm_fdone;
                    }
                    void * t261 = gm_l0;
                    gm_b16_8 t262 = gm_l5;
                    uint8_t t263 = GM_LD(uint8_t, ((uint8_t *)&gm_l25));
                    uint32_t t264 = GM_LD(uint32_t, (((uint8_t *)&gm_l25) + 4));
                    void * t265 = gm_l0;
                    gm_t88rcucg1b7uk t266 = gm_l24;
                    gm_b16_8 t267 = gm_l4;
                    unsigned __int128 t268 = gm_f_get_int_pg7p4gc(t265, GM_CONV(gm_csguankko4lmhd, t266), t267);
                    unsigned __int128 t269 = (unsigned __int128)~t268;
                    unsigned __int128 t270 = gm_f_num_ext_348kmbu(t263, t264, t269);
                    gm_f_put_uint_cddin99(t261, t262, t270);
                    GM_ST(uint8_t, (uint8_t *)&gm_l26 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l26 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l26 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l26 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l26 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l26 + 24, 0);
                    ((uint8_t *)&gm_l26)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l26 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb13:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srcj10g653a00lt, 130, 117);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l26), 32);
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
