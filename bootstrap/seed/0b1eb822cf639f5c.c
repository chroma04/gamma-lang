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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1p1gtcfi7g_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; gm_t3mf58gv9kf3n f5; } gm_ti1pf1a08scv7;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tk9n3vlila9qg;
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_ti1pf1a08scv7) == 64 && _Alignof(gm_ti1pf1a08scv7) == 8 && offsetof(gm_ti1pf1a08scv7, f0) == 0 && offsetof(gm_ti1pf1a08scv7, f1) == 16 && offsetof(gm_ti1pf1a08scv7, f2) == 24 && offsetof(gm_ti1pf1a08scv7, f3) == 32 && offsetof(gm_ti1pf1a08scv7, f4) == 40 && offsetof(gm_ti1pf1a08scv7, f5) == 48, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; uint64_t f3; void * f4; gm_tkn42u7na3t81 f5; uint64_t f6; void * f7; gm_t9qkh0rsooc8d f8; uint8_t p9[7]; void * f9; } gm_tjcptv9sagfq8;
_Static_assert(sizeof(gm_tk9n3vlila9qg) == 40 && _Alignof(gm_tk9n3vlila9qg) == 8 && offsetof(gm_tk9n3vlila9qg, f0) == 0 && offsetof(gm_tk9n3vlila9qg, f1) == 16 && offsetof(gm_tk9n3vlila9qg, f2) == 32, "layout of `(lib: string, link_name: string, variadic: bool)`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_tkaapcii86udk f0; uint64_t f1; } gm_to6glrduves6o;
typedef struct { uint64_t f0; gm_b16_8 f1; gm_t88rcucg1b7uk f2; uint8_t p3[4]; uint64_t f3; void * f4; uint8_t f5; uint8_t p6[7]; gm_th2lqbo77pvsc f6; gm_tf5srh4mp4b3i f7; void * f8; } gm_tq7qjpkmqmc5s;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tk9n3vlila9qg v0; } f1; } gm_tq9qng821udh4;
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { unsigned __int128 v0; double v1; uint8_t v2; void * v3; gm_tkaapcii86udk v4; gm_to6glrduves6o v5; void * v6; void * v7; void * v8; gm_ttggq7ng4kp3p v9; uint32_t v10; gm_ttggq7ng4kp3p v11; gm_ttggq7ng4kp3p v12; } f1; } gm_t6evimt84lndq;
_Static_assert(sizeof(gm_tjcptv9sagfq8) == 88 && _Alignof(gm_tjcptv9sagfq8) == 8 && offsetof(gm_tjcptv9sagfq8, f0) == 0 && offsetof(gm_tjcptv9sagfq8, f1) == 16 && offsetof(gm_tjcptv9sagfq8, f2) == 28 && offsetof(gm_tjcptv9sagfq8, f3) == 32 && offsetof(gm_tjcptv9sagfq8, f4) == 40 && offsetof(gm_tjcptv9sagfq8, f5) == 48 && offsetof(gm_tjcptv9sagfq8, f6) == 56 && offsetof(gm_tjcptv9sagfq8, f7) == 64 && offsetof(gm_tjcptv9sagfq8, f8) == 72 && offsetof(gm_tjcptv9sagfq8, f9) == 80, "layout of `ConstDef`");
_Static_assert(sizeof(gm_to6glrduves6o) == 32 && _Alignof(gm_to6glrduves6o) == 8 && offsetof(gm_to6glrduves6o, f0) == 0 && offsetof(gm_to6glrduves6o, f1) == 24, "layout of `(start: Place, len: u64)`");
_Static_assert(sizeof(gm_tq7qjpkmqmc5s) == 104 && _Alignof(gm_tq7qjpkmqmc5s) == 8 && offsetof(gm_tq7qjpkmqmc5s, f0) == 0 && offsetof(gm_tq7qjpkmqmc5s, f1) == 8 && offsetof(gm_tq7qjpkmqmc5s, f2) == 24 && offsetof(gm_tq7qjpkmqmc5s, f3) == 32 && offsetof(gm_tq7qjpkmqmc5s, f4) == 40 && offsetof(gm_tq7qjpkmqmc5s, f5) == 48 && offsetof(gm_tq7qjpkmqmc5s, f6) == 56 && offsetof(gm_tq7qjpkmqmc5s, f7) == 80 && offsetof(gm_tq7qjpkmqmc5s, f8) == 96, "layout of `GlobalInfo`");
_Static_assert(sizeof(gm_tq9qng821udh4) == 48 && _Alignof(gm_tq9qng821udh4) == 8 && offsetof(gm_tq9qng821udh4, f0) == 0 && offsetof(gm_tq9qng821udh4, f1) == 8, "layout of `FnKind`");
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_t6evimt84lndq) == 48 && _Alignof(gm_t6evimt84lndq) == 16 && offsetof(gm_t6evimt84lndq, f0) == 0 && offsetof(gm_t6evimt84lndq, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
struct gm_fr_borrowed_params_b39va3r {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_trqfvmjtt4sij l9; /* none */
    gm_trqfvmjtt4sij l12; /* none */
    gm_trqfvmjtt4sij l16; /* touched */
    gm_b16_8 ret;
};
struct gm_fr_cell_fn_refs_6icb85l {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_compute_steady_c2v2ffl {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* escaping */
    gm_ti1pf1a08scv7 l11; /* seen */
    gm_tjcptv9sagfq8 l14; /* c */
    gm_tq7qjpkmqmc5s l19; /* gl */
    gm_trqfvmjtt4sij l26; /* written */
    gm_trqfvmjtt4sij l30; /* w */
    gm_ti1pf1a08scv7 l33; /* captured */
    gm_trqfvmjtt4sij l34; /* steady */
    gm_trqfvmjtt4sij l41; /* row */
    gm_trqfvmjtt4sij l51; /* calls */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_direct_calls_tgjq7k6 {
    gm_frame h;
    void * l1; /* out */
    gm_tsth9qu1dv0g3 l2; /* callee */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ft2q3st {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_hs811oq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jc4kvvv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s1lbe5s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vub5ih1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_a94q16k {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_entry_hkfvh0u {
    gm_frame h;
    gm_tlcl4u558l6p5 ret;
};
struct gm_fr_find_0q6v4m5 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_efqiqfc {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_5fco664 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_msu77ef {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_hashed_pc9o49q {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_tajhkla {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_8e5a7v7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_b1hf3tu_22 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_b1hf3tu_23 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_bf6th1o {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_count_6p6ta6u {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_d7ocfqb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_ha19atc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_n1u7600 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_rammrit {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_refs_tvld7g2 {
    gm_frame h;
    gm_b16_8 l1; /* out */
    gm_b0_1 ret;
};
struct gm_fr_get_ag7vhtq {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_get_oe801t5 {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_get_s2mpo5a {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_grow_6f41m8s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_grow_kunfdes {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hash_map_l12of40 {
    gm_frame h;
    gm_ti1pf1a08scv7 ret;
};
struct gm_fr_is_pure_l81kp3k {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_hnl9lqh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_qasrbu4 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_eq_td9pjmr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_hash_a8a5e8m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_bppd0ek {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_key_hash_nkn0rq8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_list_72a1c0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_frr0ceh {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_r8qc0er {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s83jn2q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mark_9cuka66 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_max_used_gf17i5m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_mutated_locals_tltgkrt {
    gm_frame h;
    void * l0; /* g */
    void * l2; /* out */
    gm_t710lsrq1m8gk l7; /* l */
    gm_b0_1 ret;
};
struct gm_fr_pure_expr_fee5b14 {
    gm_frame h;
    void * l0; /* g */
    uint8_t l2; /* ok */
    gm_t710lsrq1m8gk l4; /* l */
    gm_tsth9qu1dv0g3 l5; /* callee */
    uint8_t ret;
};
struct gm_fr_push_69vvlrm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_f8cmgo9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_o6sr5eu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vd1290p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_15gklke {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_iucnhfg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_4f9kvh0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_dbu7qud {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_vl9m9ao {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_steady_arg_7904qej {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_steady_params_ng2sd7r {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* s */
    gm_trqfvmjtt4sij l3; /* all */
    gm_trqfvmjtt4sij l4; /* copy */
    gm_b16_8 ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_vacant_o27qdq5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_value_fn_refs_jv5jhbq {
    gm_frame h;
    gm_t6evimt84lndq l0; /* v */
    gm_t6evimt84lndq l7; /* x */
    gm_b0_1 ret;
};
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq8l669blqfv(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b16_8 gm_f_borrowed_params_b39va3r(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_borrowed_params_b39va3r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_by_ref_fi0o860(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_by_ref_fi0o860_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_captured_locals_glsvloj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_captured_locals_glsvloj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_cell_fn_refs_6icb85l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_cell_fn_refs_6icb85l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) void gm_f_compute_steady_c2v2ffl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_compute_steady_c2v2ffl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_direct_calls_tgjq7k6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_direct_calls_tgjq7k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ft2q3st(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hs811oq(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jc4kvvv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vub5ih1(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_a94q16k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_a94q16k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_hkfvh0u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint8_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_hkfvh0u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_0q6v4m5(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_efqiqfc(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_5fco664(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_msu77ef(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_pc9o49q(void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_tajhkla(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_8e5a7v7(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_22(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_23(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_bf6th1o(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_count_6p6ta6u(void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_d7ocfqb(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ha19atc(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_n1u7600(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_rammrit(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_fn_refs_tvld7g2(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_for_each_assign_place_2h4hq4r(void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_each_assign_place_k73nf5h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_each_assign_place_k73nf5h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
__attribute__((aligned(4))) void * gm_f_func_27r26el(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void * gm_f_func_27r26el_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_ag7vhtq(void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_oe801t5(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_s2mpo5a(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_6f41m8s(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_6f41m8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_kunfdes(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_kunfdes_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_grow_raw_qa22e5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) void gm_f_hash_map_l12of40(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_l12of40_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_pure_l81kp3k(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_pure_l81kp3k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_hnl9lqh(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_qasrbu4(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_a8a5e8m(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_bppd0ek(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_list_72a1c0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_72a1c0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_frr0ceh(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_frr0ceh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_r8qc0er(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_r8qc0er_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_6j075c3(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_6j075c3_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mark_9cuka66(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_mutated_locals_tltgkrt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_mutated_locals_tltgkrt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_pure_expr_fee5b14(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_pure_expr_fee5b14_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_69vvlrm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_69vvlrm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f8cmgo9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f8cmgo9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o6sr5eu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o6sr5eu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_15gklke(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_15gklke_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_iucnhfg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_iucnhfg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4f9kvh0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4f9kvh0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dbu7qud(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dbu7qud_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vl9m9ao(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vl9m9ao_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_root_local_40frg7f(void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_steady_arg_7904qej(void * a0, uint32_t a1, void * a2, gm_b16_8 a3, void * a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_steady_params_ng2sd7r(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_steady_params_ng2sd7r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_value_fn_refs_jv5jhbq(void *env, gm_node *cx, gm_node *inst, const void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_value_fn_refs_jv5jhbq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, gm_b16_8 a1, void * a2);
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash6groq37ram(const uint8_t *v, uint64_t h);
inline uint64_t gm_hash8l669blqfv(const uint8_t *v, uint64_t h);
extern const gm_k1p1gtcfi7g_t gm_k1p1gtcfi7g[1] __attribute__((aligned(8)));
extern const char gm_srca29n3fkrpbdt[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq8l669blqfv(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    return true;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ft2q3st(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ft2q3st F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hs811oq(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_hs811oq F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jc4kvvv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jc4kvvv F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s1lbe5s F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vub5ih1(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vub5ih1 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_a94q16k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_entry_a94q16k F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint8_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 511u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_msu77ef(t8, t9, t10);
            gm_l7 = t11;
            uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
            if (!t12) {
                goto gm_lb2;
            }
            uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
            gm_l4 = t13;
            void * t14 = gm_l0;
            void * t15 = GM_LD(void *, ((uint8_t *)t14));
            uint64_t t16 = gm_l4;
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 8);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 8) + 4);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
            GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t17);
            GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t21);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)1));
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 32));
    void * t24 = gm_l0;
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 8));
    uint64_t t26 = gm_f_max_used_gf17i5m(t25);
    uint8_t t27 = (t23 >= t26);
    if (t27) {
        void * t28 = gm_l0;
        gm_b0_1 t29 = gm_f_grow_kunfdes((void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 16));
    void * t32 = gm_l0;
    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 8));
    uint64_t t34 = gm_l3;
    uint64_t t35 = gm_f_vacant_o27qdq5(t31, t33, t34);
    gm_l5 = t35;
    void * t36 = gm_l0;
    void * t37 = GM_LD(void *, (((uint8_t *)t36) + 16));
    uint64_t t38 = gm_l5;
    uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t37) + (uintptr_t)t38 * 1));
    uint8_t t40 = ((t39 == ((uint8_t)255ULL)));
    if (t40) {
        void * t41 = gm_l0;
        void * t42 = gm_l0;
        uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)t42) + 32));
        uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
        if (o45) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 221, 29);
        uint64_t t46 = r44;
        GM_ST(uint64_t, (((uint8_t *)t41) + 32), t46);
    }
    void * t47 = gm_l0;
    void * t48 = GM_LD(void *, (((uint8_t *)t47) + 16));
    uint64_t t49 = gm_l5;
    uint64_t t50 = gm_l3;
    uint8_t t51 = gm_f_tag_qu2qu29(t50);
    GM_ST(uint8_t, (((uint8_t *)t48) + (uintptr_t)t49 * 1), t51);
    void * t52 = gm_l0;
    void * t53 = gm_l0;
    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 24));
    uint64_t r55; bool o56 = __builtin_add_overflow(t54, ((uint64_t)1ULL), &r55);
    if (o56) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 223, 5);
    uint64_t t57 = r55;
    GM_ST(uint64_t, (((uint8_t *)t52) + 24), t57);
    void * t58 = gm_l0;
    void * t59 = GM_LD(void *, ((uint8_t *)t58));
    uint64_t t60 = gm_l5;
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 8);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint32_t t63 = gm_l1;
    uint8_t t64 = gm_l2;
    gm_t9805qtonbsag t65;
    GM_ST(uint8_t, (uint8_t *)&t65 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t65 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint8_t, ((uint8_t *)&t65 + 4), t64);
    GM_ST(gm_t9805qtonbsag, ((uint8_t *)t62), t65);
    void * t66 = gm_l6;
    void * t67 = (void *)((uint8_t *)t66);
    void * t68 = gm_l6;
    void * t69 = (void *)(((uint8_t *)t68) + 4);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_a94q16k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_entry_a94q16k F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint8_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 511u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_nkn0rq8(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_msu77ef(t8, t9, t10);
            gm_l7 = t11;
            uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
            if (!t12) {
                goto gm_lb2;
            }
            uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
            gm_l4 = t13;
            void * t14 = gm_l0;
            void * t15 = GM_LD(void *, ((uint8_t *)t14));
            uint64_t t16 = gm_l4;
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 8);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 8) + 4);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
            GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t17);
            GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t21);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)1));
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 32));
    void * t24 = gm_l0;
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 8));
    uint64_t t26 = gm_f_max_used_gf17i5m(t25);
    uint8_t t27 = (t23 >= t26);
    if (t27) {
        void * t28 = gm_l0;
        gm_b0_1 t29 = gm_f_grow_kunfdes_sso7d0d((void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 16));
    void * t32 = gm_l0;
    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 8));
    uint64_t t34 = gm_l3;
    uint64_t t35 = gm_f_vacant_o27qdq5(t31, t33, t34);
    gm_l5 = t35;
    void * t36 = gm_l0;
    void * t37 = GM_LD(void *, (((uint8_t *)t36) + 16));
    uint64_t t38 = gm_l5;
    uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t37) + (uintptr_t)t38 * 1));
    uint8_t t40 = ((t39 == ((uint8_t)255ULL)));
    if (t40) {
        void * t41 = gm_l0;
        void * t42 = gm_l0;
        uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)t42) + 32));
        uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
        if (o45) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 221, 29);
        uint64_t t46 = r44;
        GM_ST(uint64_t, (((uint8_t *)t41) + 32), t46);
    }
    void * t47 = gm_l0;
    void * t48 = GM_LD(void *, (((uint8_t *)t47) + 16));
    uint64_t t49 = gm_l5;
    uint64_t t50 = gm_l3;
    uint8_t t51 = gm_f_tag_qu2qu29(t50);
    GM_ST(uint8_t, (((uint8_t *)t48) + (uintptr_t)t49 * 1), t51);
    void * t52 = gm_l0;
    void * t53 = gm_l0;
    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 24));
    uint64_t r55; bool o56 = __builtin_add_overflow(t54, ((uint64_t)1ULL), &r55);
    if (o56) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 223, 5);
    uint64_t t57 = r55;
    GM_ST(uint64_t, (((uint8_t *)t52) + 24), t57);
    void * t58 = gm_l0;
    void * t59 = GM_LD(void *, ((uint8_t *)t58));
    uint64_t t60 = gm_l5;
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 8);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint32_t t63 = gm_l1;
    uint8_t t64 = gm_l2;
    gm_t9805qtonbsag t65;
    GM_ST(uint8_t, (uint8_t *)&t65 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t65 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint8_t, ((uint8_t *)&t65 + 4), t64);
    GM_ST(gm_t9805qtonbsag, ((uint8_t *)t62), t65);
    void * t66 = gm_l6;
    void * t67 = (void *)((uint8_t *)t66);
    void * t68 = gm_l6;
    void * t69 = (void *)(((uint8_t *)t68) + 4);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_hkfvh0u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint8_t a2) {
    struct gm_fr_entry_hkfvh0u F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    uint8_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 527u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_bppd0ek(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_pc9o49q(t8, t9, t10);
            gm_l7 = t11;
            uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
            if (!t12) {
                goto gm_lb2;
            }
            uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
            gm_l4 = t13;
            void * t14 = gm_l0;
            void * t15 = GM_LD(void *, ((uint8_t *)t14));
            uint64_t t16 = gm_l4;
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 16);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 16) + 8);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
            GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t17);
            GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t21);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)1));
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 32));
    void * t24 = gm_l0;
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 8));
    uint64_t t26 = gm_f_max_used_gf17i5m(t25);
    uint8_t t27 = (t23 >= t26);
    if (t27) {
        void * t28 = gm_l0;
        gm_b0_1 t29 = gm_f_grow_6f41m8s((void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 16));
    void * t32 = gm_l0;
    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 8));
    uint64_t t34 = gm_l3;
    uint64_t t35 = gm_f_vacant_o27qdq5(t31, t33, t34);
    gm_l5 = t35;
    void * t36 = gm_l0;
    void * t37 = GM_LD(void *, (((uint8_t *)t36) + 16));
    uint64_t t38 = gm_l5;
    uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t37) + (uintptr_t)t38 * 1));
    uint8_t t40 = ((t39 == ((uint8_t)255ULL)));
    if (t40) {
        void * t41 = gm_l0;
        void * t42 = gm_l0;
        uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)t42) + 32));
        uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
        if (o45) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 221, 29);
        uint64_t t46 = r44;
        GM_ST(uint64_t, (((uint8_t *)t41) + 32), t46);
    }
    void * t47 = gm_l0;
    void * t48 = GM_LD(void *, (((uint8_t *)t47) + 16));
    uint64_t t49 = gm_l5;
    uint64_t t50 = gm_l3;
    uint8_t t51 = gm_f_tag_qu2qu29(t50);
    GM_ST(uint8_t, (((uint8_t *)t48) + (uintptr_t)t49 * 1), t51);
    void * t52 = gm_l0;
    void * t53 = gm_l0;
    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 24));
    uint64_t r55; bool o56 = __builtin_add_overflow(t54, ((uint64_t)1ULL), &r55);
    if (o56) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 223, 5);
    uint64_t t57 = r55;
    GM_ST(uint64_t, (((uint8_t *)t52) + 24), t57);
    void * t58 = gm_l0;
    void * t59 = GM_LD(void *, ((uint8_t *)t58));
    uint64_t t60 = gm_l5;
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 16);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint64_t t63 = gm_l1;
    uint8_t t64 = gm_l2;
    gm_tf5srh4mp4b3i t65;
    GM_ST(uint8_t, (uint8_t *)&t65 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t65 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t65 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint8_t, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)t62), t65);
    void * t66 = gm_l6;
    void * t67 = (void *)((uint8_t *)t66);
    void * t68 = gm_l6;
    void * t69 = (void *)(((uint8_t *)t68) + 8);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_entry_hkfvh0u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint8_t a2) {
    struct gm_fr_entry_hkfvh0u F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    uint8_t gm_l2; /* default */
    uint64_t gm_l3; /* h */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* i */
    void * gm_l6; /* s */
    GM_STACK_CHECK(&F, 527u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l7;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 40));
    uint64_t t7 = gm_f_key_hash_bppd0ek(t4, t6);
    gm_l3 = t7;
    {
        {
            void * t8 = gm_l0;
            void * t9 = (void *)((uint8_t *)&gm_l1);
            uint64_t t10 = gm_l3;
            gm_tf5srh4mp4b3i t11 = gm_f_find_hashed_pc9o49q(t8, t9, t10);
            gm_l7 = t11;
            uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
            if (!t12) {
                goto gm_lb2;
            }
            uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
            gm_l4 = t13;
            void * t14 = gm_l0;
            void * t15 = GM_LD(void *, ((uint8_t *)t14));
            uint64_t t16 = gm_l4;
            void * t17 = (void *)(((uint8_t *)t15) + (uintptr_t)t16 * 16);
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)t18));
            uint64_t t20 = gm_l4;
            void * t21 = (void *)((((uint8_t *)t19) + (uintptr_t)t20 * 16) + 8);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
            GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t17);
            GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t21);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)1));
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 32));
    void * t24 = gm_l0;
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 8));
    uint64_t t26 = gm_f_max_used_gf17i5m(t25);
    uint8_t t27 = (t23 >= t26);
    if (t27) {
        void * t28 = gm_l0;
        gm_b0_1 t29 = gm_f_grow_6f41m8s_sso7d0d((void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 16));
    void * t32 = gm_l0;
    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 8));
    uint64_t t34 = gm_l3;
    uint64_t t35 = gm_f_vacant_o27qdq5(t31, t33, t34);
    gm_l5 = t35;
    void * t36 = gm_l0;
    void * t37 = GM_LD(void *, (((uint8_t *)t36) + 16));
    uint64_t t38 = gm_l5;
    uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t37) + (uintptr_t)t38 * 1));
    uint8_t t40 = ((t39 == ((uint8_t)255ULL)));
    if (t40) {
        void * t41 = gm_l0;
        void * t42 = gm_l0;
        uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)t42) + 32));
        uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
        if (o45) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 221, 29);
        uint64_t t46 = r44;
        GM_ST(uint64_t, (((uint8_t *)t41) + 32), t46);
    }
    void * t47 = gm_l0;
    void * t48 = GM_LD(void *, (((uint8_t *)t47) + 16));
    uint64_t t49 = gm_l5;
    uint64_t t50 = gm_l3;
    uint8_t t51 = gm_f_tag_qu2qu29(t50);
    GM_ST(uint8_t, (((uint8_t *)t48) + (uintptr_t)t49 * 1), t51);
    void * t52 = gm_l0;
    void * t53 = gm_l0;
    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 24));
    uint64_t r55; bool o56 = __builtin_add_overflow(t54, ((uint64_t)1ULL), &r55);
    if (o56) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 223, 5);
    uint64_t t57 = r55;
    GM_ST(uint64_t, (((uint8_t *)t52) + 24), t57);
    void * t58 = gm_l0;
    void * t59 = GM_LD(void *, ((uint8_t *)t58));
    uint64_t t60 = gm_l5;
    void * t61 = (void *)(((uint8_t *)t59) + (uintptr_t)t60 * 16);
    gm_l6 = t61;
    void * t62 = gm_l6;
    uint64_t t63 = gm_l1;
    uint8_t t64 = gm_l2;
    gm_tf5srh4mp4b3i t65;
    GM_ST(uint8_t, (uint8_t *)&t65 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t65 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t65 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t65 + 0), t63);
    GM_ST(uint8_t, ((uint8_t *)&t65 + 8), t64);
    GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)t62), t65);
    void * t66 = gm_l6;
    void * t67 = (void *)((uint8_t *)t66);
    void * t68 = gm_l6;
    void * t69 = (void *)(((uint8_t *)t68) + 8);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 20, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 0), t67);
    GM_ST(void *, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 8), t69);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tlcl4u558l6p5 *)gm_out) + 16), ((uint8_t)0));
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_0q6v4m5(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_0q6v4m5 F;
    void * gm_l0; /* m */
    void * gm_l1; /* k */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 24));
    uint8_t t4 = ((t3 == ((uint64_t)0ULL)));
    if (t4) {
        gm_tf5srh4mp4b3i t5;
        memset(&t5, 0, sizeof t5);
        F.ret = t5;
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = gm_l1;
    void * t8 = gm_l1;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 40));
    uint64_t t11 = gm_f_key_hash_nkn0rq8(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_msu77ef(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_efqiqfc(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_efqiqfc F;
    void * gm_l0; /* m */
    void * gm_l1; /* k */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 24));
    uint8_t t4 = ((t3 == ((uint64_t)0ULL)));
    if (t4) {
        gm_tf5srh4mp4b3i t5;
        memset(&t5, 0, sizeof t5);
        F.ret = t5;
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = gm_l1;
    void * t8 = gm_l1;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 40));
    uint64_t t11 = gm_f_key_hash_a8a5e8m(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_5fco664(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_5fco664(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_5fco664 F;
    void * gm_l0; /* m */
    void * gm_l1; /* k */
    uint64_t gm_l2; /* h */
    uint64_t gm_l3; /* n */
    void * gm_l4; /* slots */
    gm_tpcgijhca5mmu gm_l5; /* t */
    uint64_t gm_l6; /* mask */
    uint64_t gm_l7; /* g */
    uint64_t gm_l8; /* step */
    gm_tpcgijhca5mmu gm_l9; /* w */
    gm_tpcgijhca5mmu gm_l10; /* hits */
    uint64_t gm_l11; /* l */
    uint64_t gm_l12; /* i */
    GM_STACK_CHECK(&F, 701u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l13;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    gm_l3 = t9;
    uint64_t t10 = gm_l3;
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        gm_tf5srh4mp4b3i t12;
        memset(&t12, 0, sizeof t12);
        F.ret = t12;
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    gm_l4 = t14;
    uint64_t t15 = gm_l2;
    uint8_t t16 = gm_f_tag_qu2qu29(t15);
    gm_tpcgijhca5mmu t17;
    __typeof__(((uint8_t)(t16) - (gm_v16u8){0})) v18 = ((uint8_t)(t16) - (gm_v16u8){0}); memcpy(&t17, &v18, sizeof t17);
    gm_l5 = t17;
    uint64_t t19 = gm_l3;
    uint64_t x22 = t19;
    uint64_t r20 = (uint64_t)(x22 - ((uint64_t)1ULL)); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 82, 14);
    uint64_t t23 = r20;
    if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 82, 13);
    uint64_t t24 = (uint64_t)(t23 / ((uint64_t)16ULL));
    gm_l6 = t24;
    uint64_t t25 = gm_l2;
    uint64_t t26 = (uint64_t)t25;
    uint64_t t27 = gm_l6;
    uint64_t t28 = (uint64_t)(t26 & t27);
    gm_l7 = t28;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t29 = gm_l0;
                void * t30 = GM_LD(void *, (((uint8_t *)t29) + 16));
                uint64_t t31 = gm_l7;
                gm_tpcgijhca5mmu t32 = gm_f_group_i7j2ifo(t30, t31);
                gm_l9 = t32;
                gm_tpcgijhca5mmu t33 = gm_l9;
                gm_tpcgijhca5mmu t34 = gm_l5;
                gm_v16u8 v35; memcpy(&v35, ((uint8_t *)&t33), sizeof v35);
                gm_v16u8 v36; memcpy(&v36, ((uint8_t *)&t34), sizeof v36);
                gm_v16i8 c37 = (gm_v16i8)(v35 == v36);
                gm_tpcgijhca5mmu t38;
                __typeof__((__builtin_convertvector(c37, gm_v16u8) & 1)) v39 = (__builtin_convertvector(c37, gm_v16u8) & 1); memcpy(&t38, &v39, sizeof t38);
                gm_l10 = t38;
                {
                    for (;;) {
                        gm_tpcgijhca5mmu t40 = gm_l10;
                        uint64_t t41 = 16;
                        #ifdef GM_MASK_BITS
                        uint64_t t42 = ((uint64_t)(uint16_t)__builtin_ia32_pmovmskb128(-GM_LD(gm_c16, (uint8_t *)((uint8_t *)&t40) + 0)) << 0);
                        if (t42 != 0) t41 = (size_t)__builtin_ctzll(t42);
                        #else
                        uint64_t t43 = GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t40) + 0);
                        if (t41 == 16 && t43 != 0) t41 = 0 + (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ ? (size_t)__builtin_ctzll(t43) : (size_t)__builtin_clzll(t43) - 0) / 8;
                        uint64_t t44 = GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t40) + 8);
                        if (t41 == 16 && t44 != 0) t41 = 8 + (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ ? (size_t)__builtin_ctzll(t44) : (size_t)__builtin_clzll(t44) - 0) / 8;
                        #endif
                        gm_tf5srh4mp4b3i t45;
                        if (t41 == 16) {
                        gm_tf5srh4mp4b3i t46;
                        memset(&t46, 0, sizeof t46);
                            t45 = t46;
                        } else {
                        gm_tf5srh4mp4b3i t47;
                        GM_ST(uint8_t, (uint8_t *)&t47 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t47 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t47 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t47), t41);
                        ((uint8_t *)&t47)[8] = 1;
                            t45 = t47;
                        }
                        gm_l13 = t45;
                        uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
                        if (!t48) {
                            goto gm_lb4;
                        }
                        uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                        gm_l11 = t49;
                        {
                            uint64_t t50 = gm_l7;
                            uint64_t r51; bool o52 = __builtin_mul_overflow(t50, ((uint64_t)16ULL), &r51);
                            if (o52) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 89, 18);
                            uint64_t t53 = r51;
                            uint64_t t54 = gm_l11;
                            uint64_t r55; bool o56 = __builtin_add_overflow(t53, t54, &r55);
                            if (o56) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 89, 18);
                            uint64_t t57 = r55;
                            gm_l12 = t57;
                            void * t58 = gm_l4;
                            uint64_t t59 = gm_l12;
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 12);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_qasrbu4(t60, t61);
                            if (t62) {
                                uint64_t t63 = gm_l12;
                                gm_tf5srh4mp4b3i t64;
                                GM_ST(uint8_t, (uint8_t *)&t64 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t64 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t64 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t64), t63);
                                ((uint8_t *)&t64)[8] = 1;
                                F.ret = t64;
                                goto gm_fret;
                            }
                            uint64_t t65 = gm_l11;
                            if ((uintptr_t)t65 >= (uintptr_t)(((uint64_t)16ULL))) gm_trap_index((uintptr_t)t65, ((uint64_t)16ULL), gm_srcbsc23is03ttm, 91, 13);
                            GM_ST(uint8_t, (((uint8_t *)&gm_l10) + (uintptr_t)t65 * 1), ((uint8_t)0));
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                gm_tpcgijhca5mmu t66 = gm_l9;
                gm_tpcgijhca5mmu t67;
                __typeof__(((uint8_t)(((uint8_t)255ULL)) - (gm_v16u8){0})) v68 = ((uint8_t)(((uint8_t)255ULL)) - (gm_v16u8){0}); memcpy(&t67, &v68, sizeof t67);
                gm_v16u8 v69; memcpy(&v69, ((uint8_t *)&t66), sizeof v69);
                gm_v16u8 v70; memcpy(&v70, ((uint8_t *)&t67), sizeof v70);
                gm_v16i8 c71 = (gm_v16i8)(v69 == v70);
                gm_tpcgijhca5mmu t72;
                __typeof__((__builtin_convertvector(c71, gm_v16u8) & 1)) v73 = (__builtin_convertvector(c71, gm_v16u8) & 1); memcpy(&t72, &v73, sizeof t72);
                uint8_t t74;
                #ifdef GM_MASK_BITS
                t74 = (uint8_t)(((uint64_t)(uint16_t)__builtin_ia32_pmovmskb128(-GM_LD(gm_c16, (uint8_t *)((uint8_t *)&t72) + 0)) << 0) != 0);
                #else
                t74 = (uint8_t)((GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t72) + 0) | GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t72) + 8)) != 0);
                #endif
                if (t74) {
                    gm_tf5srh4mp4b3i t75;
                    memset(&t75, 0, sizeof t75);
                    F.ret = t75;
                    goto gm_fret;
                }
                uint64_t t76 = gm_l8;
                uint64_t r77; bool o78 = __builtin_add_overflow(t76, ((uint64_t)1ULL), &r77);
                if (o78) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 94, 9);
                uint64_t t79 = r77;
                gm_l8 = t79;
                uint64_t t80 = gm_l7;
                uint64_t t81 = gm_l8;
                uint64_t r82; bool o83 = __builtin_add_overflow(t80, t81, &r82);
                if (o83) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 95, 14);
                uint64_t t84 = r82;
                uint64_t t85 = gm_l6;
                uint64_t t86 = (uint64_t)(t84 & t85);
                gm_l7 = t86;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_msu77ef(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_msu77ef F;
    void * gm_l0; /* m */
    void * gm_l1; /* k */
    uint64_t gm_l2; /* h */
    uint64_t gm_l3; /* n */
    void * gm_l4; /* slots */
    gm_tpcgijhca5mmu gm_l5; /* t */
    uint64_t gm_l6; /* mask */
    uint64_t gm_l7; /* g */
    uint64_t gm_l8; /* step */
    gm_tpcgijhca5mmu gm_l9; /* w */
    gm_tpcgijhca5mmu gm_l10; /* hits */
    uint64_t gm_l11; /* l */
    uint64_t gm_l12; /* i */
    GM_STACK_CHECK(&F, 701u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l13;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    gm_l3 = t9;
    uint64_t t10 = gm_l3;
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        gm_tf5srh4mp4b3i t12;
        memset(&t12, 0, sizeof t12);
        F.ret = t12;
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    gm_l4 = t14;
    uint64_t t15 = gm_l2;
    uint8_t t16 = gm_f_tag_qu2qu29(t15);
    gm_tpcgijhca5mmu t17;
    __typeof__(((uint8_t)(t16) - (gm_v16u8){0})) v18 = ((uint8_t)(t16) - (gm_v16u8){0}); memcpy(&t17, &v18, sizeof t17);
    gm_l5 = t17;
    uint64_t t19 = gm_l3;
    uint64_t x22 = t19;
    uint64_t r20 = (uint64_t)(x22 - ((uint64_t)1ULL)); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 82, 14);
    uint64_t t23 = r20;
    if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 82, 13);
    uint64_t t24 = (uint64_t)(t23 / ((uint64_t)16ULL));
    gm_l6 = t24;
    uint64_t t25 = gm_l2;
    uint64_t t26 = (uint64_t)t25;
    uint64_t t27 = gm_l6;
    uint64_t t28 = (uint64_t)(t26 & t27);
    gm_l7 = t28;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t29 = gm_l0;
                void * t30 = GM_LD(void *, (((uint8_t *)t29) + 16));
                uint64_t t31 = gm_l7;
                gm_tpcgijhca5mmu t32 = gm_f_group_i7j2ifo(t30, t31);
                gm_l9 = t32;
                gm_tpcgijhca5mmu t33 = gm_l9;
                gm_tpcgijhca5mmu t34 = gm_l5;
                gm_v16u8 v35; memcpy(&v35, ((uint8_t *)&t33), sizeof v35);
                gm_v16u8 v36; memcpy(&v36, ((uint8_t *)&t34), sizeof v36);
                gm_v16i8 c37 = (gm_v16i8)(v35 == v36);
                gm_tpcgijhca5mmu t38;
                __typeof__((__builtin_convertvector(c37, gm_v16u8) & 1)) v39 = (__builtin_convertvector(c37, gm_v16u8) & 1); memcpy(&t38, &v39, sizeof t38);
                gm_l10 = t38;
                {
                    for (;;) {
                        gm_tpcgijhca5mmu t40 = gm_l10;
                        uint64_t t41 = 16;
                        #ifdef GM_MASK_BITS
                        uint64_t t42 = ((uint64_t)(uint16_t)__builtin_ia32_pmovmskb128(-GM_LD(gm_c16, (uint8_t *)((uint8_t *)&t40) + 0)) << 0);
                        if (t42 != 0) t41 = (size_t)__builtin_ctzll(t42);
                        #else
                        uint64_t t43 = GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t40) + 0);
                        if (t41 == 16 && t43 != 0) t41 = 0 + (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ ? (size_t)__builtin_ctzll(t43) : (size_t)__builtin_clzll(t43) - 0) / 8;
                        uint64_t t44 = GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t40) + 8);
                        if (t41 == 16 && t44 != 0) t41 = 8 + (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ ? (size_t)__builtin_ctzll(t44) : (size_t)__builtin_clzll(t44) - 0) / 8;
                        #endif
                        gm_tf5srh4mp4b3i t45;
                        if (t41 == 16) {
                        gm_tf5srh4mp4b3i t46;
                        memset(&t46, 0, sizeof t46);
                            t45 = t46;
                        } else {
                        gm_tf5srh4mp4b3i t47;
                        GM_ST(uint8_t, (uint8_t *)&t47 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t47 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t47 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t47), t41);
                        ((uint8_t *)&t47)[8] = 1;
                            t45 = t47;
                        }
                        gm_l13 = t45;
                        uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
                        if (!t48) {
                            goto gm_lb4;
                        }
                        uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                        gm_l11 = t49;
                        {
                            uint64_t t50 = gm_l7;
                            uint64_t r51; bool o52 = __builtin_mul_overflow(t50, ((uint64_t)16ULL), &r51);
                            if (o52) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 89, 18);
                            uint64_t t53 = r51;
                            uint64_t t54 = gm_l11;
                            uint64_t r55; bool o56 = __builtin_add_overflow(t53, t54, &r55);
                            if (o56) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 89, 18);
                            uint64_t t57 = r55;
                            gm_l12 = t57;
                            void * t58 = gm_l4;
                            uint64_t t59 = gm_l12;
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 8);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_td9pjmr(t60, t61);
                            if (t62) {
                                uint64_t t63 = gm_l12;
                                gm_tf5srh4mp4b3i t64;
                                GM_ST(uint8_t, (uint8_t *)&t64 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t64 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t64 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t64), t63);
                                ((uint8_t *)&t64)[8] = 1;
                                F.ret = t64;
                                goto gm_fret;
                            }
                            uint64_t t65 = gm_l11;
                            if ((uintptr_t)t65 >= (uintptr_t)(((uint64_t)16ULL))) gm_trap_index((uintptr_t)t65, ((uint64_t)16ULL), gm_srcbsc23is03ttm, 91, 13);
                            GM_ST(uint8_t, (((uint8_t *)&gm_l10) + (uintptr_t)t65 * 1), ((uint8_t)0));
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                gm_tpcgijhca5mmu t66 = gm_l9;
                gm_tpcgijhca5mmu t67;
                __typeof__(((uint8_t)(((uint8_t)255ULL)) - (gm_v16u8){0})) v68 = ((uint8_t)(((uint8_t)255ULL)) - (gm_v16u8){0}); memcpy(&t67, &v68, sizeof t67);
                gm_v16u8 v69; memcpy(&v69, ((uint8_t *)&t66), sizeof v69);
                gm_v16u8 v70; memcpy(&v70, ((uint8_t *)&t67), sizeof v70);
                gm_v16i8 c71 = (gm_v16i8)(v69 == v70);
                gm_tpcgijhca5mmu t72;
                __typeof__((__builtin_convertvector(c71, gm_v16u8) & 1)) v73 = (__builtin_convertvector(c71, gm_v16u8) & 1); memcpy(&t72, &v73, sizeof t72);
                uint8_t t74;
                #ifdef GM_MASK_BITS
                t74 = (uint8_t)(((uint64_t)(uint16_t)__builtin_ia32_pmovmskb128(-GM_LD(gm_c16, (uint8_t *)((uint8_t *)&t72) + 0)) << 0) != 0);
                #else
                t74 = (uint8_t)((GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t72) + 0) | GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t72) + 8)) != 0);
                #endif
                if (t74) {
                    gm_tf5srh4mp4b3i t75;
                    memset(&t75, 0, sizeof t75);
                    F.ret = t75;
                    goto gm_fret;
                }
                uint64_t t76 = gm_l8;
                uint64_t r77; bool o78 = __builtin_add_overflow(t76, ((uint64_t)1ULL), &r77);
                if (o78) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 94, 9);
                uint64_t t79 = r77;
                gm_l8 = t79;
                uint64_t t80 = gm_l7;
                uint64_t t81 = gm_l8;
                uint64_t r82; bool o83 = __builtin_add_overflow(t80, t81, &r82);
                if (o83) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 95, 14);
                uint64_t t84 = r82;
                uint64_t t85 = gm_l6;
                uint64_t t86 = (uint64_t)(t84 & t85);
                gm_l7 = t86;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_pc9o49q(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_hashed_pc9o49q F;
    void * gm_l0; /* m */
    void * gm_l1; /* k */
    uint64_t gm_l2; /* h */
    uint64_t gm_l3; /* n */
    void * gm_l4; /* slots */
    gm_tpcgijhca5mmu gm_l5; /* t */
    uint64_t gm_l6; /* mask */
    uint64_t gm_l7; /* g */
    uint64_t gm_l8; /* step */
    gm_tpcgijhca5mmu gm_l9; /* w */
    gm_tpcgijhca5mmu gm_l10; /* hits */
    uint64_t gm_l11; /* l */
    uint64_t gm_l12; /* i */
    GM_STACK_CHECK(&F, 701u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l13;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    gm_l3 = t9;
    uint64_t t10 = gm_l3;
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        gm_tf5srh4mp4b3i t12;
        memset(&t12, 0, sizeof t12);
        F.ret = t12;
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    gm_l4 = t14;
    uint64_t t15 = gm_l2;
    uint8_t t16 = gm_f_tag_qu2qu29(t15);
    gm_tpcgijhca5mmu t17;
    __typeof__(((uint8_t)(t16) - (gm_v16u8){0})) v18 = ((uint8_t)(t16) - (gm_v16u8){0}); memcpy(&t17, &v18, sizeof t17);
    gm_l5 = t17;
    uint64_t t19 = gm_l3;
    uint64_t x22 = t19;
    uint64_t r20 = (uint64_t)(x22 - ((uint64_t)1ULL)); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 82, 14);
    uint64_t t23 = r20;
    if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 82, 13);
    uint64_t t24 = (uint64_t)(t23 / ((uint64_t)16ULL));
    gm_l6 = t24;
    uint64_t t25 = gm_l2;
    uint64_t t26 = (uint64_t)t25;
    uint64_t t27 = gm_l6;
    uint64_t t28 = (uint64_t)(t26 & t27);
    gm_l7 = t28;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t29 = gm_l0;
                void * t30 = GM_LD(void *, (((uint8_t *)t29) + 16));
                uint64_t t31 = gm_l7;
                gm_tpcgijhca5mmu t32 = gm_f_group_i7j2ifo(t30, t31);
                gm_l9 = t32;
                gm_tpcgijhca5mmu t33 = gm_l9;
                gm_tpcgijhca5mmu t34 = gm_l5;
                gm_v16u8 v35; memcpy(&v35, ((uint8_t *)&t33), sizeof v35);
                gm_v16u8 v36; memcpy(&v36, ((uint8_t *)&t34), sizeof v36);
                gm_v16i8 c37 = (gm_v16i8)(v35 == v36);
                gm_tpcgijhca5mmu t38;
                __typeof__((__builtin_convertvector(c37, gm_v16u8) & 1)) v39 = (__builtin_convertvector(c37, gm_v16u8) & 1); memcpy(&t38, &v39, sizeof t38);
                gm_l10 = t38;
                {
                    for (;;) {
                        gm_tpcgijhca5mmu t40 = gm_l10;
                        uint64_t t41 = 16;
                        #ifdef GM_MASK_BITS
                        uint64_t t42 = ((uint64_t)(uint16_t)__builtin_ia32_pmovmskb128(-GM_LD(gm_c16, (uint8_t *)((uint8_t *)&t40) + 0)) << 0);
                        if (t42 != 0) t41 = (size_t)__builtin_ctzll(t42);
                        #else
                        uint64_t t43 = GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t40) + 0);
                        if (t41 == 16 && t43 != 0) t41 = 0 + (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ ? (size_t)__builtin_ctzll(t43) : (size_t)__builtin_clzll(t43) - 0) / 8;
                        uint64_t t44 = GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t40) + 8);
                        if (t41 == 16 && t44 != 0) t41 = 8 + (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ ? (size_t)__builtin_ctzll(t44) : (size_t)__builtin_clzll(t44) - 0) / 8;
                        #endif
                        gm_tf5srh4mp4b3i t45;
                        if (t41 == 16) {
                        gm_tf5srh4mp4b3i t46;
                        memset(&t46, 0, sizeof t46);
                            t45 = t46;
                        } else {
                        gm_tf5srh4mp4b3i t47;
                        GM_ST(uint8_t, (uint8_t *)&t47 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t47 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t47 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t47), t41);
                        ((uint8_t *)&t47)[8] = 1;
                            t45 = t47;
                        }
                        gm_l13 = t45;
                        uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
                        if (!t48) {
                            goto gm_lb4;
                        }
                        uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                        gm_l11 = t49;
                        {
                            uint64_t t50 = gm_l7;
                            uint64_t r51; bool o52 = __builtin_mul_overflow(t50, ((uint64_t)16ULL), &r51);
                            if (o52) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 89, 18);
                            uint64_t t53 = r51;
                            uint64_t t54 = gm_l11;
                            uint64_t r55; bool o56 = __builtin_add_overflow(t53, t54, &r55);
                            if (o56) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 89, 18);
                            uint64_t t57 = r55;
                            gm_l12 = t57;
                            void * t58 = gm_l4;
                            uint64_t t59 = gm_l12;
                            void * t60 = (void *)(((uint8_t *)t58) + (uintptr_t)t59 * 16);
                            void * t61 = gm_l1;
                            uint8_t t62 = gm_f_key_eq_hnl9lqh(t60, t61);
                            if (t62) {
                                uint64_t t63 = gm_l12;
                                gm_tf5srh4mp4b3i t64;
                                GM_ST(uint8_t, (uint8_t *)&t64 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t64 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t64 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t64), t63);
                                ((uint8_t *)&t64)[8] = 1;
                                F.ret = t64;
                                goto gm_fret;
                            }
                            uint64_t t65 = gm_l11;
                            if ((uintptr_t)t65 >= (uintptr_t)(((uint64_t)16ULL))) gm_trap_index((uintptr_t)t65, ((uint64_t)16ULL), gm_srcbsc23is03ttm, 91, 13);
                            GM_ST(uint8_t, (((uint8_t *)&gm_l10) + (uintptr_t)t65 * 1), ((uint8_t)0));
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                gm_tpcgijhca5mmu t66 = gm_l9;
                gm_tpcgijhca5mmu t67;
                __typeof__(((uint8_t)(((uint8_t)255ULL)) - (gm_v16u8){0})) v68 = ((uint8_t)(((uint8_t)255ULL)) - (gm_v16u8){0}); memcpy(&t67, &v68, sizeof t67);
                gm_v16u8 v69; memcpy(&v69, ((uint8_t *)&t66), sizeof v69);
                gm_v16u8 v70; memcpy(&v70, ((uint8_t *)&t67), sizeof v70);
                gm_v16i8 c71 = (gm_v16i8)(v69 == v70);
                gm_tpcgijhca5mmu t72;
                __typeof__((__builtin_convertvector(c71, gm_v16u8) & 1)) v73 = (__builtin_convertvector(c71, gm_v16u8) & 1); memcpy(&t72, &v73, sizeof t72);
                uint8_t t74;
                #ifdef GM_MASK_BITS
                t74 = (uint8_t)(((uint64_t)(uint16_t)__builtin_ia32_pmovmskb128(-GM_LD(gm_c16, (uint8_t *)((uint8_t *)&t72) + 0)) << 0) != 0);
                #else
                t74 = (uint8_t)((GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t72) + 0) | GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t72) + 8)) != 0);
                #endif
                if (t74) {
                    gm_tf5srh4mp4b3i t75;
                    memset(&t75, 0, sizeof t75);
                    F.ret = t75;
                    goto gm_fret;
                }
                uint64_t t76 = gm_l8;
                uint64_t r77; bool o78 = __builtin_add_overflow(t76, ((uint64_t)1ULL), &r77);
                if (o78) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 94, 9);
                uint64_t t79 = r77;
                gm_l8 = t79;
                uint64_t t80 = gm_l7;
                uint64_t t81 = gm_l8;
                uint64_t r82; bool o83 = __builtin_add_overflow(t80, t81, &r82);
                if (o83) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 95, 14);
                uint64_t t84 = r82;
                uint64_t t85 = gm_l6;
                uint64_t t86 = (uint64_t)(t84 & t85);
                gm_l7 = t86;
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_tajhkla(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_tajhkla F;
    void * gm_l0; /* m */
    void * gm_l1; /* k */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 24));
    uint8_t t4 = ((t3 == ((uint64_t)0ULL)));
    if (t4) {
        gm_tf5srh4mp4b3i t5;
        memset(&t5, 0, sizeof t5);
        F.ret = t5;
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = gm_l1;
    void * t8 = gm_l1;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 40));
    uint64_t t11 = gm_f_key_hash_bppd0ek(t8, t10);
    gm_tf5srh4mp4b3i t12 = gm_f_find_hashed_pc9o49q(t6, t7, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_8e5a7v7(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_8e5a7v7 F;
    void * gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_fn_refs_tvld7g2 *)((&F.h)->up))->l1));
    gm_f_fn_refs_tvld7g2(t2, t3);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_22(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_22 F;
    void * gm_l0; /* slot */
    uint64_t gm_l1; /* seed */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    if ((uintptr_t)t2 % 8 != 0) gm_trap_misaligned((uintptr_t)t2, 8, gm_srcbsc23is03ttm, 129, 142);
    void * t3 = t2;
    void * t4 = (void *)((uint8_t *)t3);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_f_key_hash_bppd0ek(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_b1hf3tu_23(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_b1hf3tu_23 F;
    void * gm_l0; /* slot */
    uint64_t gm_l1; /* seed */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    if ((uintptr_t)t2 % 4 != 0) gm_trap_misaligned((uintptr_t)t2, 4, gm_srcbsc23is03ttm, 129, 142);
    void * t3 = t2;
    void * t4 = (void *)((uint8_t *)t3);
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_f_key_hash_nkn0rq8(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_count_6p6ta6u(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_count_6p6ta6u F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t3) + 456) + 8));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ha19atc(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_ha19atc F;
    void * gm_l0; /* x */
    GM_STACK_CHECK(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&((struct gm_fr_pure_expr_fee5b14 *)((&F.h)->up))->l2));
    if (t2) {
        void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_pure_expr_fee5b14 *)((&F.h)->up))->l0));
        void * t4 = gm_l0;
        uint8_t t5 = gm_f_pure_expr_fee5b14((void *)NULL, cx, NULL, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l1 = t5;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t6 = gm_l1;
    GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_pure_expr_fee5b14 *)((&F.h)->up))->l2), t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_n1u7600(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_n1u7600 F;
    void * gm_l0; /* x */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_direct_calls_tgjq7k6 *)((&F.h)->up))->l1));
    gm_b0_1 t4 = gm_f_direct_calls_tgjq7k6((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_rammrit(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_rammrit F;
    void * gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mutated_locals_tltgkrt *)((&F.h)->up))->l0));
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mutated_locals_tltgkrt *)((&F.h)->up))->l2));
    gm_b0_1 t5 = gm_f_mutated_locals_tltgkrt((void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_ag7vhtq(void * a0, gm_tcc1rq4n1avb2 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_ag7vhtq F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 122u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_efqiqfc(t2, t3);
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
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 12) + 8));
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
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_oe801t5(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_oe801t5 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 118u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_0q6v4m5(t2, t3);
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
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 8) + 4));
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
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_s2mpo5a(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_s2mpo5a F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 122u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_tajhkla(t2, t3);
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
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 190, 12);
    uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 16) + 8));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_group_i7j2ifo F;
    void * gm_l0; /* ctrl */
    uint64_t gm_l1; /* g */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint64_t r4; bool o5 = __builtin_mul_overflow(t3, ((uint64_t)16ULL), &r4);
    if (o5) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 31, 70);
    uint64_t t6 = r4;
    uint64_t t7 = gm_l1;
    uint64_t r8; bool o9 = __builtin_mul_overflow(t7, ((uint64_t)16ULL), &r8);
    if (o9) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 31, 81);
    uint64_t t10 = r8;
    uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)16ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 31, 81);
    uint64_t t13 = r11;
    uint64_t t14 = ((uintptr_t)t13) - (uintptr_t)t6;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(((uint8_t *)t2 + (uintptr_t)t6 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(t14));
    if ((uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t15) + 8)) < 16) gm_trap_lanes("load", 16, GM_LD(uintptr_t, ((uint8_t *)&t15) + 8), gm_srcbsc23is03ttm, 31, 54);
    gm_tpcgijhca5mmu t16;
    memcpy(&t16, GM_LD(void *, ((uint8_t *)&t15)), 16);
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_6f41m8s(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_6f41m8s F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_22));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_6f41m8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_6f41m8s F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)16ULL), ((uint64_t)8ULL), ((void *)gm_f_fn_b1hf3tu_22));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_kunfdes(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_kunfdes F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_23));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_grow_kunfdes_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_grow_kunfdes F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    gm_b0_1 t4 = gm_f_grow_raw_qa22e5v_sso7d0d((void *)NULL, cx, NULL, t3, ((uint64_t)8ULL), ((uint64_t)4ULL), ((void *)gm_f_fn_b1hf3tu_23));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_l12of40_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_l12of40 F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_f_empty_slice_jc4kvvv();
    gm_b16_8 t3 = gm_f_empty_slice_ijtp9lo();
    gm_l1 = t3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t5 = t4;
    uint64_t t6 = gm_l0;
    gm_t3mf58gv9kf3n t7 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 0), t2);
    GM_ST(void *, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 16), t5);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 32), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 40), t6);
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_ti1pf1a08scv7 *)gm_out) + 48), t7);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_hnl9lqh(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_hnl9lqh F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 109u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * gm_l3;
    {
        {
            gm_l3 = ((void *)0);
            uint8_t t4 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
            if (!t4) {
                goto gm_lb2;
            }
            void * t5 = GM_LD(void *, ((uint8_t *)&gm_l3));
            gm_l2 = t5;
            void * t6 = gm_l2;
            void * t7 = gm_l0;
            void * t8 = gm_l1;
            void * t9 = t6;
            uint8_t t10;
            t10 = ((uint8_t (*)(void *, void *))t9)(t7, t8);
            F.ret = t10;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)t11));
    void * t13 = gm_l1;
    uint64_t t14 = GM_LD(uint64_t, ((uint8_t *)t13));
    uint8_t t15 = ((t12 == t14));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_qasrbu4(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_qasrbu4 F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 109u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * gm_l3;
    {
        {
            gm_l3 = ((void *)0);
            uint8_t t4 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
            if (!t4) {
                goto gm_lb2;
            }
            void * t5 = GM_LD(void *, ((uint8_t *)&gm_l3));
            gm_l2 = t5;
            void * t6 = gm_l2;
            void * t7 = gm_l0;
            void * t8 = gm_l1;
            void * t9 = t6;
            uint8_t t10;
            t10 = ((uint8_t (*)(void *, void *))t9)(t7, t8);
            F.ret = t10;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    gm_tcc1rq4n1avb2 t12 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)t11));
    void * t13 = gm_l1;
    gm_tcc1rq4n1avb2 t14 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)t13));
    uint8_t t15 = (gm_eq8l669blqfv(((uint8_t *)&t12), ((uint8_t *)&t14)));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_td9pjmr(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_eq_td9pjmr F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 101u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * gm_l3;
    {
        {
            gm_l3 = ((void *)0);
            uint8_t t4 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
            if (!t4) {
                goto gm_lb2;
            }
            void * t5 = GM_LD(void *, ((uint8_t *)&gm_l3));
            gm_l2 = t5;
            void * t6 = gm_l2;
            void * t7 = gm_l0;
            void * t8 = gm_l1;
            void * t9 = t6;
            uint8_t t10;
            t10 = ((uint8_t (*)(void *, void *))t9)(t7, t8);
            F.ret = t10;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)t11));
    void * t13 = gm_l1;
    uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)t13));
    uint8_t t15 = ((t12 == t14));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_a8a5e8m(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_a8a5e8m F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * gm_l3;
    {
        {
            gm_l3 = ((void *)0);
            uint8_t t4 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
            if (!t4) {
                goto gm_lb2;
            }
            void * t5 = GM_LD(void *, ((uint8_t *)&gm_l3));
            gm_l2 = t5;
            void * t6 = gm_l2;
            void * t7 = gm_l0;
            uint64_t t8 = gm_l1;
            void * t9 = t6;
            uint64_t t10;
            t10 = ((uint64_t (*)(void *, uint64_t))t9)(t7, t8);
            F.ret = t10;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    gm_tcc1rq4n1avb2 t12 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash8l669blqfv(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_bppd0ek(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_bppd0ek F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * gm_l3;
    {
        {
            gm_l3 = ((void *)0);
            uint8_t t4 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
            if (!t4) {
                goto gm_lb2;
            }
            void * t5 = GM_LD(void *, ((uint8_t *)&gm_l3));
            gm_l2 = t5;
            void * t6 = gm_l2;
            void * t7 = gm_l0;
            uint64_t t8 = gm_l1;
            void * t9 = t6;
            uint64_t t10;
            t10 = ((uint64_t (*)(void *, uint64_t))t9)(t7, t8);
            F.ret = t10;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash6groq37ram(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_nkn0rq8(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_hash_nkn0rq8 F;
    void * gm_l0; /* k */
    uint64_t gm_l1; /* seed */
    void * gm_l2; /* f */
    GM_STACK_CHECK(&F, 125u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * gm_l3;
    {
        {
            gm_l3 = ((void *)0);
            uint8_t t4 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
            if (!t4) {
                goto gm_lb2;
            }
            void * t5 = GM_LD(void *, ((uint8_t *)&gm_l3));
            gm_l2 = t5;
            void * t6 = gm_l2;
            void * t7 = gm_l0;
            uint64_t t8 = gm_l1;
            void * t9 = t6;
            uint64_t t10;
            t10 = ((uint64_t (*)(void *, uint64_t))t9)(t7, t8);
            F.ret = t10;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)t11));
    uint64_t t13 = gm_l1;
    uint64_t t14 = gm_hash467d5cm1d5(((uint8_t *)&t12), 0xcbf29ce484222325ULL ^ (uint64_t)t13);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_list_72a1c0b(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_72a1c0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vub5ih1();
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
inline __attribute__((aligned(4))) void gm_f_list_72a1c0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_72a1c0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vub5ih1();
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
inline __attribute__((aligned(4))) void gm_f_list_frr0ceh(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_frr0ceh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hs811oq();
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
inline __attribute__((aligned(4))) void gm_f_list_frr0ceh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_frr0ceh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hs811oq();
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
inline __attribute__((aligned(4))) void gm_f_list_r8qc0er(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_r8qc0er F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ft2q3st();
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
inline __attribute__((aligned(4))) void gm_f_list_r8qc0er_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_r8qc0er F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ft2q3st();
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
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s83jn2q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s1lbe5s();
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
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s83jn2q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s1lbe5s();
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mark_9cuka66(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_mark_9cuka66 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* l */
    GM_STACK_CHECK(&F, 77u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9805qtonbsag gm_l2;
    {
        {
            void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mutated_locals_tltgkrt *)((&F.h)->up))->l0));
            void * t5 = GM_LD(void *, ((uint8_t *)t4));
            void * t6 = GM_LD(void *, ((uint8_t *)t5));
            void * t7 = gm_l0;
            gm_t9805qtonbsag t8 = gm_f_root_local_40frg7f(t6, t7);
            gm_l2 = t8;
            uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l2))[4] != 0);
            if (!t9) {
                goto gm_lb2;
            }
            uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            gm_l1 = t10;
            void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mutated_locals_tltgkrt *)((&F.h)->up))->l2));
            uint32_t t12 = gm_l1;
            gm_b0_1 t13 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t11, t12);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_max_used_gf17i5m(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_max_used_gf17i5m F;
    uint64_t gm_l0; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 121, 38);
    uint64_t t3 = (uint64_t)(t2 / ((uint64_t)8ULL));
    uint64_t r4; bool o5 = __builtin_mul_overflow(t3, ((uint64_t)7ULL), &r4);
    if (o5) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 121, 38);
    uint64_t t6 = r4;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_69vvlrm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_69vvlrm F;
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
        gm_b16_8 t9 = gm_f_empty_slice_vub5ih1();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4f9kvh0((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_69vvlrm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_69vvlrm F;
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
        gm_b16_8 t9 = gm_f_empty_slice_vub5ih1();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4f9kvh0_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f8cmgo9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_f8cmgo9 F;
    void * gm_l0; /* l */
    gm_tiilmfd16v3fc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_hs811oq();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_dbu7qud((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)a1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f8cmgo9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_f8cmgo9 F;
    void * gm_l0; /* l */
    gm_tiilmfd16v3fc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_hs811oq();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_dbu7qud_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)a1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o6sr5eu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_o6sr5eu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ft2q3st();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vl9m9ao((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o6sr5eu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_o6sr5eu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ft2q3st();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vl9m9ao_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hkmvuvc((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hkmvuvc_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_15gklke(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint8_t a2) {
    struct gm_fr_put_15gklke F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    uint8_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_f_entry_hkfvh0u((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint8_t t7 = gm_l2;
        GM_ST(uint8_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_15gklke_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint8_t a2) {
    struct gm_fr_put_15gklke F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    uint8_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_f_entry_hkfvh0u_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint8_t t7 = gm_l2;
        GM_ST(uint8_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_iucnhfg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_put_iucnhfg F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint8_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_f_entry_a94q16k((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint8_t t7 = gm_l2;
        GM_ST(uint8_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_put_iucnhfg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_put_iucnhfg F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint8_t gm_l2; /* v */
    gm_tlcl4u558l6p5 gm_l3; /* e */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_f_entry_a94q16k_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 16));
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
        uint8_t t7 = gm_l2;
        GM_ST(uint8_t, ((uint8_t *)t6), t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4f9kvh0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4f9kvh0 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4f9kvh0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4f9kvh0 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dbu7qud(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_dbu7qud F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dbu7qud_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_dbu7qud F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hkmvuvc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hkmvuvc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vl9m9ao(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vl9m9ao F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vl9m9ao_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vl9m9ao F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tag_qu2qu29 F;
    uint64_t gm_l0; /* h */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)((uint64_t)t2 * (uint64_t)((uint64_t)11400714819323198485ULL));
    unsigned __int128 n4 = (unsigned __int128)((uint64_t)57ULL);
    if (n4 >= 64) gm_trap_shift((uint64_t)n4, "u64", gm_srcbsc23is03ttm, 28, 29);
    uint64_t t5 = (uint64_t)(t3 >> (int)n4);
    uint8_t t6 = (uint8_t)t5;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_vacant_o27qdq5(void * a0, uint64_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_vacant_o27qdq5 F;
    void * gm_l0; /* ctrl */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* h */
    uint64_t gm_l3; /* mask */
    uint64_t gm_l4; /* g */
    uint64_t gm_l5; /* step */
    uint64_t gm_l6; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 361u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l7;
    uint64_t t7 = gm_l1;
    uint64_t x10 = t7;
    uint64_t r8 = (uint64_t)(x10 - ((uint64_t)1ULL)); bool o9 = r8 > x10;
    if (o9) gm_trap("integer overflow in `-`", gm_srcbsc23is03ttm, 109, 14);
    uint64_t t11 = r8;
    if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_srcbsc23is03ttm, 109, 13);
    uint64_t t12 = (uint64_t)(t11 / ((uint64_t)16ULL));
    gm_l3 = t12;
    uint64_t t13 = gm_l2;
    uint64_t t14 = (uint64_t)t13;
    uint64_t t15 = gm_l3;
    uint64_t t16 = (uint64_t)(t14 & t15);
    gm_l4 = t16;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t17 = gm_l0;
                        uint64_t t18 = gm_l4;
                        gm_tpcgijhca5mmu t19 = gm_f_group_i7j2ifo(t17, t18);
                        gm_tpcgijhca5mmu t20;
                        __typeof__(((uint8_t)(((uint8_t)128ULL)) - (gm_v16u8){0})) v21 = ((uint8_t)(((uint8_t)128ULL)) - (gm_v16u8){0}); memcpy(&t20, &v21, sizeof t20);
                        gm_v16u8 v22; memcpy(&v22, ((uint8_t *)&t19), sizeof v22);
                        gm_v16u8 v23; memcpy(&v23, ((uint8_t *)&t20), sizeof v23);
                        gm_v16i8 c24 = (gm_v16i8)(v22 >= v23);
                        gm_tpcgijhca5mmu t25;
                        __typeof__((__builtin_convertvector(c24, gm_v16u8) & 1)) v26 = (__builtin_convertvector(c24, gm_v16u8) & 1); memcpy(&t25, &v26, sizeof t25);
                        uint64_t t27 = 16;
                        #ifdef GM_MASK_BITS
                        uint64_t t28 = ((uint64_t)(uint16_t)__builtin_ia32_pmovmskb128(-GM_LD(gm_c16, (uint8_t *)((uint8_t *)&t25) + 0)) << 0);
                        if (t28 != 0) t27 = (size_t)__builtin_ctzll(t28);
                        #else
                        uint64_t t29 = GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t25) + 0);
                        if (t27 == 16 && t29 != 0) t27 = 0 + (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ ? (size_t)__builtin_ctzll(t29) : (size_t)__builtin_clzll(t29) - 0) / 8;
                        uint64_t t30 = GM_LD(uint64_t, (uint8_t *)((uint8_t *)&t25) + 8);
                        if (t27 == 16 && t30 != 0) t27 = 8 + (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ ? (size_t)__builtin_ctzll(t30) : (size_t)__builtin_clzll(t30) - 0) / 8;
                        #endif
                        gm_tf5srh4mp4b3i t31;
                        if (t27 == 16) {
                        gm_tf5srh4mp4b3i t32;
                        memset(&t32, 0, sizeof t32);
                            t31 = t32;
                        } else {
                        gm_tf5srh4mp4b3i t33;
                        GM_ST(uint8_t, (uint8_t *)&t33 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t33 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t33 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t33), t27);
                        ((uint8_t *)&t33)[8] = 1;
                            t31 = t33;
                        }
                        gm_l7 = t31;
                        uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
                        if (!t34) {
                            goto gm_lb5;
                        }
                        uint64_t t35 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                        gm_l6 = t35;
                        uint64_t t36 = gm_l4;
                        uint64_t r37; bool o38 = __builtin_mul_overflow(t36, ((uint64_t)16ULL), &r37);
                        if (o38) gm_trap("integer overflow in `*`", gm_srcbsc23is03ttm, 113, 76);
                        uint64_t t39 = r37;
                        uint64_t t40 = gm_l6;
                        uint64_t r41; bool o42 = __builtin_add_overflow(t39, t40, &r41);
                        if (o42) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 113, 76);
                        uint64_t t43 = r41;
                        F.ret = t43;
                        goto gm_fret;
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t44 = gm_l5;
                uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)1ULL), &r45);
                if (o46) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 114, 9);
                uint64_t t47 = r45;
                gm_l5 = t47;
                uint64_t t48 = gm_l4;
                uint64_t t49 = gm_l5;
                uint64_t r50; bool o51 = __builtin_add_overflow(t48, t49, &r50);
                if (o51) gm_trap("integer overflow in `+`", gm_srcbsc23is03ttm, 115, 14);
                uint64_t t52 = r50;
                uint64_t t53 = gm_l3;
                uint64_t t54 = (uint64_t)(t52 & t53);
                gm_l4 = t54;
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
inline uint64_t gm_hash467d5cm1d5(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint32_t, v));
}
inline uint64_t gm_hash6groq37ram(const uint8_t *v, uint64_t h) {
    return gm_mix64(h, (uint64_t)GM_LD(uint64_t, v));
}
inline uint64_t gm_hash8l669blqfv(const uint8_t *v, uint64_t h) {
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 0));
    h = gm_mix64(h, (uint64_t)GM_LD(uint32_t, v + 4));
    return h;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_borrowed_params_b39va3r(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_borrowed_params_b39va3r F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* def */
    uint8_t gm_l4; /* any */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* p */
    uint8_t gm_l8; /* c */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    void * gm_l15; /* body */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    uint32_t gm_l20; /* p */
    GM_STACK_CHECK(&F, 1074u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tn68el8d14vku gm_l21;
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    uint32_t t26 = gm_l1;
    void * t27 = gm_f_func_27r26el((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t27;
    void * t28 = gm_l0;
    uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t28) + 1240) + 2));
    if (t29) {
        void * t30 = gm_l2;
        uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t30) + 32) + 8));
        gm_b16_8 t32 = gm_f_make_fill_6j075c3((void *)NULL, cx, NULL, t31, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k1p1gtcfi7g)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t32;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t33;
        gm_f_list_s83jn2q((void *)&t33, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t33;
    }
    gm_l4 = ((uint8_t)0);
    void * t34 = gm_l2;
    gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t34) + 32));
    gm_l5 = t35;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t36 = gm_l6;
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb1;
            }
            {
                void * t39 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t41 = gm_l6;
                {
                    {
                        uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)t39) + (uintptr_t)t41 * 4));
                        gm_l7 = t42;
                        void * t43 = gm_l0;
                        void * t44 = (void *)(((uint8_t *)t43) + 8);
                        void * t45 = gm_l2;
                        void * t46 = GM_LD(void *, (((uint8_t *)t45) + 48));
                        uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t45) + 48) + 8));
                        uint32_t t48 = gm_l7;
                        if ((uintptr_t)t48 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t48, t47, gm_srca29n3fkrpbdt, 27, 26);
                        gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t46) + (uintptr_t)t48 * 40) + 16));
                        uint8_t t50 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t44, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t50;
                        void * t51 = (void *)((uint8_t *)&F.l3);
                        uint8_t t52 = gm_l8;
                        gm_b0_1 t53 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t51, t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t54 = gm_l8;
                        if (t54) {
                            gm_l4 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 26, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t55 = gm_l6;
            uint64_t t56 = (uint64_t)((uint64_t)t55 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t56;
        }
    }
gm_lb1:;
    uint8_t t57 = gm_l4;
    uint8_t t58 = (uint8_t)!t57;
    if (t58) {
        gm_trqfvmjtt4sij t59;
        gm_f_list_s83jn2q((void *)&t59, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t59;
        void * t60 = gm_l2;
        gm_b16_8 t61 = GM_LD(gm_b16_8, (((uint8_t *)t60) + 32));
        gm_l10 = t61;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t62 = gm_l11;
                uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t64 = (t62 < t63);
                if (!t64) {
                    goto gm_lb6;
                }
                {
                    void * t65 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t67 = gm_l11;
                    {
                        {
                            void * t68 = (void *)((uint8_t *)&F.l9);
                            gm_b0_1 t69 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t68, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 33, 9);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t70 = gm_l11;
                uint64_t t71 = (uint64_t)((uint64_t)t70 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t71;
            }
        }
gm_lb6:;
        gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        F.ret = t72;
        goto gm_fret;
    }
    void * t73 = gm_l0;
    uint32_t t74 = gm_l1;
    uint8_t t75 = gm_f_is_pure_l81kp3k((void *)NULL, cx, NULL, t73, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t76 = (uint8_t)!t75;
    if (t76) {
        void * t77 = gm_l0;
        uint32_t t78 = gm_l1;
        gm_b16_8 t79 = gm_f_steady_params_ng2sd7r((void *)NULL, cx, NULL, t77, t78);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t79;
        goto gm_fret;
    }
    void * t80 = gm_l2;
    uint8_t t81 = (uint8_t)(GM_LD(void *, (((uint8_t *)t80) + 152)) != 0);
    if (t81) {
        void * t82 = GM_LD(void *, (((uint8_t *)t80) + 152));
        gm_l15 = t82;
    } else {
        gm_trqfvmjtt4sij t83;
        gm_f_list_s83jn2q((void *)&t83, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t83;
        void * t84 = gm_l2;
        gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)t84) + 32));
        gm_l13 = t85;
        gm_l14 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t86 = gm_l14;
                uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                uint8_t t88 = (t86 < t87);
                if (!t88) {
                    goto gm_lb11;
                }
                {
                    void * t89 = GM_LD(void *, ((uint8_t *)&gm_l13));
                    uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                    uint64_t t91 = gm_l14;
                    {
                        {
                            void * t92 = (void *)((uint8_t *)&F.l12);
                            gm_b0_1 t93 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t92, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 39, 9);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t94 = gm_l14;
                uint64_t t95 = (uint64_t)((uint64_t)t94 + (uint64_t)((uint64_t)1ULL));
                gm_l14 = t95;
            }
        }
gm_lb11:;
        gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
        F.ret = t96;
        goto gm_fret;
    }
    void * t97 = gm_l15;
    gm_l15 = t97;
    {
        gm_trqfvmjtt4sij t98;
        gm_f_list_go2qg0b((void *)&t98, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t98;
    }
    void * t99 = gm_l0;
    void * t100 = gm_l15;
    void * t101 = (void *)((uint8_t *)&F.l16);
    gm_b0_1 t102 = gm_f_mutated_locals_tltgkrt((void *)NULL, cx, NULL, t99, t100, t101);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t103 = gm_l2;
    gm_b16_8 t104 = GM_LD(gm_b16_8, (((uint8_t *)t103) + 32));
    gm_l17 = t104;
    gm_l18 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t105 = gm_l18;
            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
            uint8_t t107 = (t105 < t106);
            if (!t107) {
                goto gm_lb16;
            }
            {
                uint64_t t108 = gm_l18;
                void * t109 = GM_LD(void *, ((uint8_t *)&gm_l17));
                uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint64_t t111 = gm_l18;
                uint32_t t112 = GM_LD(uint32_t, (((uint8_t *)t109) + (uintptr_t)t111 * 4));
                gm_tn68el8d14vku t113;
                GM_ST(uint32_t, (uint8_t *)&t113 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t113 + 0), t108);
                GM_ST(uint32_t, ((uint8_t *)&t113 + 8), t112);
                gm_l21 = t113;
                {
                    {
                        uint64_t t114 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                        gm_l19 = t114;
                        uint32_t t115 = GM_LD(uint32_t, (((uint8_t *)&gm_l21) + 8));
                        gm_l20 = t115;
                        {
                            {
                                void * t116 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint64_t t118 = gm_l19;
                                if ((uintptr_t)t118 >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)t118, t117, gm_srca29n3fkrpbdt, 45, 12);
                                uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)t116) + (uintptr_t)t118 * 1));
                                if (!t119) {
                                    goto gm_lb22;
                                }
                                uint32_t t120 = gm_l20;
                                gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                uint8_t t122 = 0;
                                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t121) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t121))) + i * 4, ((uint8_t *)&t120))) { t122 = 1; break; }
                                uint8_t t123 = (uint8_t)(t122);
                                if (!t123) {
                                    goto gm_lb22;
                                }
                                void * t124 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t125 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint64_t t126 = gm_l19;
                                if ((uintptr_t)t126 >= (uintptr_t)(t125)) gm_trap_index((uintptr_t)t126, t125, gm_srca29n3fkrpbdt, 45, 38);
                                GM_ST(uint8_t, (((uint8_t *)t124) + (uintptr_t)t126 * 1), ((uint8_t)0));
                                goto gm_lb21;
                            }
gm_lb22:;
                        }
gm_lb21:;
                        goto gm_lb19;
                    }
gm_lb20:;
                    gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 44, 5);
                }
gm_lb19:;
            }
gm_lb18:;
            uint64_t t127 = gm_l18;
            uint64_t t128 = (uint64_t)((uint64_t)t127 + (uint64_t)((uint64_t)1ULL));
            gm_l18 = t128;
        }
    }
gm_lb16:;
    gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    F.ret = t129;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_borrowed_params_b39va3r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_borrowed_params_b39va3r F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* def */
    uint8_t gm_l4; /* any */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* p */
    uint8_t gm_l8; /* c */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    void * gm_l15; /* body */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    uint32_t gm_l20; /* p */
    GM_STACK_CHECK(&F, 1074u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tn68el8d14vku gm_l21;
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    uint32_t t26 = gm_l1;
    void * t27 = gm_f_func_27r26el_sso7d0d((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t27;
    void * t28 = gm_l0;
    uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t28) + 1240) + 2));
    if (t29) {
        void * t30 = gm_l2;
        uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t30) + 32) + 8));
        gm_b16_8 t32 = gm_f_make_fill_6j075c3_sso7d0d((void *)NULL, cx, NULL, t31, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k1p1gtcfi7g)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t32;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t33;
        gm_f_list_s83jn2q_sso7d0d((void *)&t33, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t33;
    }
    gm_l4 = ((uint8_t)0);
    void * t34 = gm_l2;
    gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t34) + 32));
    gm_l5 = t35;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t36 = gm_l6;
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb1;
            }
            {
                void * t39 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t41 = gm_l6;
                {
                    {
                        uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)t39) + (uintptr_t)t41 * 4));
                        gm_l7 = t42;
                        void * t43 = gm_l0;
                        void * t44 = (void *)(((uint8_t *)t43) + 8);
                        void * t45 = gm_l2;
                        void * t46 = GM_LD(void *, (((uint8_t *)t45) + 48));
                        uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t45) + 48) + 8));
                        uint32_t t48 = gm_l7;
                        if ((uintptr_t)t48 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t48, t47, gm_srca29n3fkrpbdt, 27, 26);
                        gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t46) + (uintptr_t)t48 * 40) + 16));
                        uint8_t t50 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t44, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t50;
                        void * t51 = (void *)((uint8_t *)&F.l3);
                        uint8_t t52 = gm_l8;
                        gm_b0_1 t53 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t51, t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t54 = gm_l8;
                        if (t54) {
                            gm_l4 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 26, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t55 = gm_l6;
            uint64_t t56 = (uint64_t)((uint64_t)t55 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t56;
        }
    }
gm_lb1:;
    uint8_t t57 = gm_l4;
    uint8_t t58 = (uint8_t)!t57;
    if (t58) {
        gm_trqfvmjtt4sij t59;
        gm_f_list_s83jn2q_sso7d0d((void *)&t59, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t59;
        void * t60 = gm_l2;
        gm_b16_8 t61 = GM_LD(gm_b16_8, (((uint8_t *)t60) + 32));
        gm_l10 = t61;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t62 = gm_l11;
                uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t64 = (t62 < t63);
                if (!t64) {
                    goto gm_lb6;
                }
                {
                    void * t65 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t67 = gm_l11;
                    {
                        {
                            void * t68 = (void *)((uint8_t *)&F.l9);
                            gm_b0_1 t69 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t68, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 33, 9);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t70 = gm_l11;
                uint64_t t71 = (uint64_t)((uint64_t)t70 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t71;
            }
        }
gm_lb6:;
        gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        F.ret = t72;
        goto gm_fret;
    }
    void * t73 = gm_l0;
    uint32_t t74 = gm_l1;
    uint8_t t75 = gm_f_is_pure_l81kp3k_sso7d0d((void *)NULL, cx, NULL, t73, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t76 = (uint8_t)!t75;
    if (t76) {
        void * t77 = gm_l0;
        uint32_t t78 = gm_l1;
        gm_b16_8 t79 = gm_f_steady_params_ng2sd7r_sso7d0d((void *)NULL, cx, NULL, t77, t78);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t79;
        goto gm_fret;
    }
    void * t80 = gm_l2;
    uint8_t t81 = (uint8_t)(GM_LD(void *, (((uint8_t *)t80) + 152)) != 0);
    if (t81) {
        void * t82 = GM_LD(void *, (((uint8_t *)t80) + 152));
        gm_l15 = t82;
    } else {
        gm_trqfvmjtt4sij t83;
        gm_f_list_s83jn2q_sso7d0d((void *)&t83, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t83;
        void * t84 = gm_l2;
        gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)t84) + 32));
        gm_l13 = t85;
        gm_l14 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t86 = gm_l14;
                uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                uint8_t t88 = (t86 < t87);
                if (!t88) {
                    goto gm_lb11;
                }
                {
                    void * t89 = GM_LD(void *, ((uint8_t *)&gm_l13));
                    uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                    uint64_t t91 = gm_l14;
                    {
                        {
                            void * t92 = (void *)((uint8_t *)&F.l12);
                            gm_b0_1 t93 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t92, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 39, 9);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t94 = gm_l14;
                uint64_t t95 = (uint64_t)((uint64_t)t94 + (uint64_t)((uint64_t)1ULL));
                gm_l14 = t95;
            }
        }
gm_lb11:;
        gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
        F.ret = t96;
        goto gm_fret;
    }
    void * t97 = gm_l15;
    gm_l15 = t97;
    {
        gm_trqfvmjtt4sij t98;
        gm_f_list_go2qg0b_sso7d0d((void *)&t98, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t98;
    }
    void * t99 = gm_l0;
    void * t100 = gm_l15;
    void * t101 = (void *)((uint8_t *)&F.l16);
    gm_b0_1 t102 = gm_f_mutated_locals_tltgkrt_sso7d0d((void *)NULL, cx, NULL, t99, t100, t101);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t103 = gm_l2;
    gm_b16_8 t104 = GM_LD(gm_b16_8, (((uint8_t *)t103) + 32));
    gm_l17 = t104;
    gm_l18 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t105 = gm_l18;
            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
            uint8_t t107 = (t105 < t106);
            if (!t107) {
                goto gm_lb16;
            }
            {
                uint64_t t108 = gm_l18;
                void * t109 = GM_LD(void *, ((uint8_t *)&gm_l17));
                uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint64_t t111 = gm_l18;
                uint32_t t112 = GM_LD(uint32_t, (((uint8_t *)t109) + (uintptr_t)t111 * 4));
                gm_tn68el8d14vku t113;
                GM_ST(uint32_t, (uint8_t *)&t113 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t113 + 0), t108);
                GM_ST(uint32_t, ((uint8_t *)&t113 + 8), t112);
                gm_l21 = t113;
                {
                    {
                        uint64_t t114 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                        gm_l19 = t114;
                        uint32_t t115 = GM_LD(uint32_t, (((uint8_t *)&gm_l21) + 8));
                        gm_l20 = t115;
                        {
                            {
                                void * t116 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint64_t t118 = gm_l19;
                                if ((uintptr_t)t118 >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)t118, t117, gm_srca29n3fkrpbdt, 45, 12);
                                uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)t116) + (uintptr_t)t118 * 1));
                                if (!t119) {
                                    goto gm_lb22;
                                }
                                uint32_t t120 = gm_l20;
                                gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                uint8_t t122 = 0;
                                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t121) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t121))) + i * 4, ((uint8_t *)&t120))) { t122 = 1; break; }
                                uint8_t t123 = (uint8_t)(t122);
                                if (!t123) {
                                    goto gm_lb22;
                                }
                                void * t124 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t125 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint64_t t126 = gm_l19;
                                if ((uintptr_t)t126 >= (uintptr_t)(t125)) gm_trap_index((uintptr_t)t126, t125, gm_srca29n3fkrpbdt, 45, 38);
                                GM_ST(uint8_t, (((uint8_t *)t124) + (uintptr_t)t126 * 1), ((uint8_t)0));
                                goto gm_lb21;
                            }
gm_lb22:;
                        }
gm_lb21:;
                        goto gm_lb19;
                    }
gm_lb20:;
                    gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 44, 5);
                }
gm_lb19:;
            }
gm_lb18:;
            uint64_t t127 = gm_l18;
            uint64_t t128 = (uint64_t)((uint64_t)t127 + (uint64_t)((uint64_t)1ULL));
            gm_l18 = t128;
        }
    }
gm_lb16:;
    gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    F.ret = t129;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_cell_fn_refs_6icb85l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_cell_fn_refs_6icb85l F;
    void * gm_l0; /* cell */
    gm_b16_8 gm_l1; /* out */
    void * gm_l2; /* seen */
    uint64_t gm_l3; /* key */
    GM_STACK_CHECK(&F, 127u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l4;
    gm_tqs5p4n2tq19v gm_l5;
    void * t5 = gm_l0;
    uint64_t t6 = (uintptr_t)t5;
    gm_l3 = t6;
    void * t7 = gm_l2;
    uint64_t t8 = gm_l3;
    gm_tqs5p4n2tq19v t9 = gm_f_get_s2mpo5a(t7, t8);
    gm_l5 = t9;
    {
        {
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l5))[1] != 0);
            if (t10) {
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
        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 227, 8);
    }
gm_lb1:;
    uint8_t t11 = gm_l4;
    if (t11) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t12 = gm_l2;
    uint64_t t13 = gm_l3;
    gm_b0_1 t14 = gm_f_put_15gklke((void *)NULL, cx, NULL, t12, t13, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t15 = gm_l0;
    gm_b16_8 t16 = gm_l1;
    void * t17 = gm_l2;
    gm_b0_1 t18 = gm_f_value_fn_refs_jv5jhbq((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)t15)), t16, t17);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_cell_fn_refs_6icb85l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_cell_fn_refs_6icb85l F;
    void * gm_l0; /* cell */
    gm_b16_8 gm_l1; /* out */
    void * gm_l2; /* seen */
    uint64_t gm_l3; /* key */
    GM_STACK_CHECK(&F, 127u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l4;
    gm_tqs5p4n2tq19v gm_l5;
    void * t5 = gm_l0;
    uint64_t t6 = (uintptr_t)t5;
    gm_l3 = t6;
    void * t7 = gm_l2;
    uint64_t t8 = gm_l3;
    gm_tqs5p4n2tq19v t9 = gm_f_get_s2mpo5a(t7, t8);
    gm_l5 = t9;
    {
        {
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l5))[1] != 0);
            if (t10) {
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
        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 227, 8);
    }
gm_lb1:;
    uint8_t t11 = gm_l4;
    if (t11) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t12 = gm_l2;
    uint64_t t13 = gm_l3;
    gm_b0_1 t14 = gm_f_put_15gklke_sso7d0d((void *)NULL, cx, NULL, t12, t13, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t15 = gm_l0;
    gm_b16_8 t16 = gm_l1;
    void * t17 = gm_l2;
    gm_b0_1 t18 = gm_f_value_fn_refs_jv5jhbq_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)t15)), t16, t17);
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
__attribute__((aligned(4))) void gm_f_compute_steady_c2v2ffl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_compute_steady_c2v2ffl F;
    void * gm_l0; /* g */
    void * gm_l1; /* prog */
    uint64_t gm_l2; /* n */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    void * gm_l9; /* d */
    void * gm_l10; /* b */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    void * gm_l15; /* x */
    void * gm_l16; /* cell */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    void * gm_l20; /* cell */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint32_t gm_l23; /* f */
    uint32_t gm_l24; /* h */
    uint8_t gm_l25; /* debug_info */
    uint64_t gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* i */
    void * gm_l31; /* d */
    void * gm_l32; /* b */
    uint64_t gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* i */
    void * gm_l38; /* d */
    uint32_t gm_l39; /* f */
    uint8_t gm_l40; /* eligible */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint32_t gm_l44; /* p */
    uint64_t gm_l45; /* <tmp> */
    uint64_t gm_l46; /* <tmp> */
    uint64_t gm_l47; /* i */
    void * gm_l48; /* d */
    void * gm_l49; /* b */
    uint32_t gm_l50; /* caller */
    gm_b16_8 gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    gm_tiilmfd16v3fc gm_l54; /* c */
    gm_b16_8 gm_l55; /* row */
    uint64_t gm_l56; /* <tmp> */
    uint64_t gm_l57; /* <tmp> */
    uint64_t gm_l58; /* k */
    GM_STACK_CHECK(&F, 2554u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l59;
    uint8_t gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    uint8_t gm_l67;
    uint8_t gm_l68;
    gm_tqs5p4n2tq19v gm_l69;
    {
        void * t80 = gm_l0;
        void * t81 = GM_LD(void *, ((uint8_t *)t80));
        gm_l1 = t81;
        void * t82 = gm_l1;
        uint64_t t83 = gm_f_fn_count_6p6ta6u(t82);
        gm_l2 = t83;
        gm_trqfvmjtt4sij t84;
        gm_f_list_s83jn2q((void *)&t84, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t84;
        gm_l5 = ((uint64_t)0ULL);
        uint64_t t85 = gm_l2;
        gm_l4 = t85;
        {
            for (;;) {
                uint64_t t86 = gm_l5;
                uint64_t t87 = gm_l4;
                uint8_t t88 = (t86 < t87);
                if (!t88) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            void * t89 = (void *)((uint8_t *)&F.l3);
                            gm_b0_1 t90 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t89, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 70, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t91 = gm_l5;
                uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t92;
            }
        }
gm_lb1:;
        gm_l7 = ((uint64_t)0ULL);
        uint64_t t93 = gm_l2;
        gm_l6 = t93;
        {
            for (;;) {
                uint64_t t94 = gm_l7;
                uint64_t t95 = gm_l6;
                uint8_t t96 = (t94 < t95);
                if (!t96) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t97 = gm_l7;
                            gm_l8 = t97;
                            void * t98 = gm_l1;
                            uint64_t t99 = gm_l8;
                            if (!((uint64_t)(t99) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srca29n3fkrpbdt, 72, 24);
                            uint32_t t100 = (uint32_t)t99;
                            void * t101 = gm_f_func_27r26el((void *)NULL, cx, NULL, t98, t100);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l9 = t101;
                            {
                                {
                                    void * t102 = gm_l9;
                                    uint8_t t103 = (uint8_t)(GM_LD(void *, (((uint8_t *)t102) + 152)) != 0);
                                    if (!t103) {
                                        goto gm_lb12;
                                    }
                                    void * t104 = GM_LD(void *, (((uint8_t *)t102) + 152));
                                    gm_l10 = t104;
                                    void * t105 = gm_l10;
                                    gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                                    gm_f_fn_refs_tvld7g2(t105, t106);
                                    goto gm_lb11;
                                }
gm_lb12:;
                            }
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 71, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t107 = gm_l7;
                uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
                gm_l7 = t108;
            }
        }
gm_lb6:;
        gm_ti1pf1a08scv7 t109;
        gm_f_hash_map_l12of40((void *)&t109, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t109;
    }
    {
        void * t110 = gm_l1;
        void * t111 = GM_LD(void *, ((uint8_t *)t110));
        gm_b16_8 t112 = GM_LD(gm_b16_8, (((uint8_t *)t111) + 2280));
        gm_l12 = t112;
        gm_l13 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t113 = gm_l13;
                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint8_t t115 = (t113 < t114);
                if (!t115) {
                    goto gm_lb13;
                }
                {
                    void * t116 = GM_LD(void *, ((uint8_t *)&gm_l12));
                    uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint64_t t118 = gm_l13;
                    {
                        {
                            memmove(((uint8_t *)&F.l14), (((uint8_t *)t116) + (uintptr_t)t118 * 88), 88);
                            {
                                {
                                    uint8_t t119 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l14) + 64)) != 0);
                                    if (!t119) {
                                        goto gm_lb19;
                                    }
                                    void * t120 = GM_LD(void *, (((uint8_t *)&F.l14) + 64));
                                    gm_l15 = t120;
                                    void * t121 = gm_l15;
                                    gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                                    gm_f_fn_refs_tvld7g2(t121, t122);
                                    goto gm_lb18;
                                }
gm_lb19:;
                            }
gm_lb18:;
                            {
                                {
                                    uint8_t t123 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l14) + 80)) != 0);
                                    if (!t123) {
                                        goto gm_lb21;
                                    }
                                    void * t124 = GM_LD(void *, (((uint8_t *)&F.l14) + 80));
                                    gm_l16 = t124;
                                    void * t125 = gm_l16;
                                    gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                                    void * t127 = (void *)((uint8_t *)&F.l11);
                                    gm_b0_1 t128 = gm_f_value_fn_refs_jv5jhbq((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)t125)), t126, t127);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb20;
                                }
gm_lb21:;
                            }
gm_lb20:;
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 76, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t129 = gm_l13;
                uint64_t t130 = (uint64_t)((uint64_t)t129 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t130;
            }
        }
gm_lb13:;
        void * t131 = gm_l1;
        void * t132 = GM_LD(void *, ((uint8_t *)t131));
        gm_b16_8 t133 = GM_LD(gm_b16_8, (((uint8_t *)t132) + 1752));
        gm_l17 = t133;
        gm_l18 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t134 = gm_l18;
                uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint8_t t136 = (t134 < t135);
                if (!t136) {
                    goto gm_lb22;
                }
                {
                    void * t137 = GM_LD(void *, ((uint8_t *)&gm_l17));
                    uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint64_t t139 = gm_l18;
                    {
                        {
                            memmove(((uint8_t *)&F.l19), (((uint8_t *)t137) + (uintptr_t)t139 * 104), 104);
                            {
                                {
                                    uint8_t t140 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l19) + 96)) != 0);
                                    if (!t140) {
                                        goto gm_lb28;
                                    }
                                    void * t141 = GM_LD(void *, (((uint8_t *)&F.l19) + 96));
                                    gm_l20 = t141;
                                    void * t142 = gm_l20;
                                    gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                                    void * t144 = (void *)((uint8_t *)&F.l11);
                                    gm_b0_1 t145 = gm_f_value_fn_refs_jv5jhbq((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)t142)), t143, t144);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb27;
                                }
gm_lb28:;
                            }
gm_lb27:;
                            goto gm_lb25;
                        }
gm_lb26:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 80, 5);
                    }
gm_lb25:;
                }
gm_lb24:;
                uint64_t t146 = gm_l18;
                uint64_t t147 = (uint64_t)((uint64_t)t146 + (uint64_t)((uint64_t)1ULL));
                gm_l18 = t147;
            }
        }
gm_lb22:;
    }
    {
        void * t148 = gm_l1;
        void * t149 = GM_LD(void *, ((uint8_t *)t148));
        gm_b16_8 t150 = GM_LD(gm_b16_8, (((uint8_t *)t149) + 1032));
        gm_l21 = t150;
        gm_l22 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t151 = gm_l22;
                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                uint8_t t153 = (t151 < t152);
                if (!t153) {
                    goto gm_lb29;
                }
                {
                    void * t154 = GM_LD(void *, ((uint8_t *)&gm_l21));
                    uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                    uint64_t t156 = gm_l22;
                    {
                        {
                            uint32_t t157 = GM_LD(uint32_t, (((uint8_t *)t154) + (uintptr_t)t156 * 4));
                            gm_l23 = t157;
                            void * t158 = GM_LD(void *, ((uint8_t *)&F.l3));
                            uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                            uint32_t t160 = gm_l23;
                            if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_srca29n3fkrpbdt, 83, 34);
                            GM_ST(uint8_t, (((uint8_t *)t158) + (uintptr_t)t160 * 1), ((uint8_t)1));
                            goto gm_lb32;
                        }
gm_lb33:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 83, 5);
                    }
gm_lb32:;
                }
gm_lb31:;
                uint64_t t161 = gm_l22;
                uint64_t t162 = (uint64_t)((uint64_t)t161 + (uint64_t)((uint64_t)1ULL));
                gm_l22 = t162;
            }
        }
gm_lb29:;
        {
            {
                void * t163 = gm_l1;
                void * t164 = GM_LD(void *, ((uint8_t *)t163));
                uint8_t t165 = (uint8_t)(((((uint8_t *)t164) + 1072))[4] != 0);
                if (!t165) {
                    goto gm_lb35;
                }
                uint32_t t166 = GM_LD(uint32_t, (((uint8_t *)t164) + 1072));
                gm_l24 = t166;
                void * t167 = GM_LD(void *, ((uint8_t *)&F.l3));
                uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                uint32_t t169 = gm_l24;
                if ((uintptr_t)t169 >= (uintptr_t)(t168)) gm_trap_index((uintptr_t)t169, t168, gm_srca29n3fkrpbdt, 84, 32);
                GM_ST(uint8_t, (((uint8_t *)t167) + (uintptr_t)t169 * 1), ((uint8_t)1));
                goto gm_lb34;
            }
gm_lb35:;
        }
gm_lb34:;
        void * t170 = gm_l0;
        uint8_t t171 = GM_LD(uint8_t, ((((uint8_t *)t170) + 1240) + 3));
        gm_l25 = t171;
        gm_trqfvmjtt4sij t172;
        gm_f_list_r8qc0er((void *)&t172, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l26 = t172;
        gm_l28 = ((uint64_t)0ULL);
        uint64_t t173 = gm_l2;
        gm_l27 = t173;
        {
            for (;;) {
                uint64_t t174 = gm_l28;
                uint64_t t175 = gm_l27;
                uint8_t t176 = (t174 < t175);
                if (!t176) {
                    goto gm_lb36;
                }
                {
                    {
                        {
                            uint64_t t177 = gm_l28;
                            gm_l29 = t177;
                            gm_trqfvmjtt4sij t178;
                            gm_f_list_go2qg0b((void *)&t178, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l30 = t178;
                            void * t179 = gm_l1;
                            uint64_t t180 = gm_l29;
                            if (!((uint64_t)(t180) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srca29n3fkrpbdt, 90, 24);
                            uint32_t t181 = (uint32_t)t180;
                            void * t182 = gm_f_func_27r26el((void *)NULL, cx, NULL, t179, t181);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l31 = t182;
                            {
                                {
                                    void * t183 = gm_l31;
                                    uint8_t t184 = (uint8_t)(GM_LD(void *, (((uint8_t *)t183) + 152)) != 0);
                                    if (!t184) {
                                        goto gm_lb42;
                                    }
                                    void * t185 = GM_LD(void *, (((uint8_t *)t183) + 152));
                                    gm_l32 = t185;
                                    void * t186 = gm_l0;
                                    void * t187 = gm_l32;
                                    void * t188 = (void *)((uint8_t *)&F.l30);
                                    gm_b0_1 t189 = gm_f_mutated_locals_tltgkrt((void *)NULL, cx, NULL, t186, t187, t188);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb41;
                                }
gm_lb42:;
                            }
gm_lb41:;
                            void * t190 = (void *)((uint8_t *)&F.l26);
                            gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
                            gm_b0_1 t192 = gm_f_push_o6sr5eu((void *)NULL, cx, NULL, t190, t191);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb39;
                        }
gm_lb40:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 88, 5);
                    }
gm_lb39:;
                }
gm_lb38:;
                uint64_t t193 = gm_l28;
                uint64_t t194 = (uint64_t)((uint64_t)t193 + (uint64_t)((uint64_t)1ULL));
                gm_l28 = t194;
            }
        }
gm_lb36:;
    }
    {
        void * t195 = gm_l0;
        gm_ti1pf1a08scv7 t196;
        gm_f_captured_locals_glsvloj((void *)&t196, (void *)NULL, cx, NULL, t195);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l33 = t196;
        gm_trqfvmjtt4sij t197;
        gm_f_list_72a1c0b((void *)&t197, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l34 = t197;
        gm_l36 = ((uint64_t)0ULL);
        uint64_t t198 = gm_l2;
        gm_l35 = t198;
        {
            for (;;) {
                uint64_t t199 = gm_l36;
                uint64_t t200 = gm_l35;
                uint8_t t201 = (t199 < t200);
                if (!t201) {
                    goto gm_lb43;
                }
                {
                    {
                        {
                            uint64_t t202 = gm_l36;
                            gm_l37 = t202;
                            void * t203 = gm_l1;
                            uint64_t t204 = gm_l37;
                            if (!((uint64_t)(t204) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srca29n3fkrpbdt, 97, 24);
                            uint32_t t205 = (uint32_t)t204;
                            void * t206 = gm_f_func_27r26el((void *)NULL, cx, NULL, t203, t205);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l38 = t206;
                            uint64_t t207 = gm_l37;
                            if (!((uint64_t)(t207) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srca29n3fkrpbdt, 98, 14);
                            uint32_t t208 = (uint32_t)t207;
                            gm_l39 = t208;
                            uint8_t t209 = gm_l25;
                            uint8_t t210 = (uint8_t)!t209;
                            if (t210) {
                                void * t211 = gm_l38;
                                gm_tq9qng821udh4 t212 = GM_LD(gm_tq9qng821udh4, (((uint8_t *)t211) + 96));
                                uint8_t t213 = GM_LD(uint8_t, (((uint8_t *)&t212) + 0));
                                uint8_t t214 = (uint8_t)((t213 == ((uint8_t)0ULL)));
                                gm_tq9qng821udh4 t215;
                                memset(&t215, 0, sizeof t215);
                                GM_ST(uint8_t, ((uint8_t *)&t215 + 0), ((uint8_t)0ULL));
                                gm_l62 = t214;
                            } else {
                                gm_l62 = ((uint8_t)0);
                            }
                            uint8_t t216 = gm_l62;
                            if (t216) {
                                void * t217 = gm_l38;
                                {
                                    {
                                        uint8_t t218 = (uint8_t)(((((uint8_t *)t217) + 88))[4] != 0);
                                        if (t218) {
                                            goto gm_lb49;
                                        }
                                        gm_l63 = ((uint8_t)1);
                                        goto gm_lb48;
                                    }
gm_lb49:;
                                    {
                                        gm_l63 = ((uint8_t)0);
                                        goto gm_lb48;
                                    }
gm_lb50:;
                                    gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 99, 61);
                                }
gm_lb48:;
                                uint8_t t219 = gm_l63;
                                gm_l61 = t219;
                            } else {
                                gm_l61 = ((uint8_t)0);
                            }
                            uint8_t t220 = gm_l61;
                            if (t220) {
                                void * t221 = gm_l38;
                                {
                                    {
                                        uint8_t t222 = (uint8_t)(GM_LD(void *, (((uint8_t *)t221) + 152)) != 0);
                                        if (t222) {
                                            goto gm_lb52;
                                        }
                                        gm_l64 = ((uint8_t)0);
                                        goto gm_lb51;
                                    }
gm_lb52:;
                                    {
                                        gm_l64 = ((uint8_t)1);
                                        goto gm_lb51;
                                    }
gm_lb53:;
                                    gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 99, 82);
                                }
gm_lb51:;
                                uint8_t t223 = gm_l64;
                                gm_l60 = t223;
                            } else {
                                gm_l60 = ((uint8_t)0);
                            }
                            uint8_t t224 = gm_l60;
                            if (t224) {
                                void * t225 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint64_t t227 = gm_l37;
                                if ((uintptr_t)t227 >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)t227, t226, gm_srca29n3fkrpbdt, 99, 109);
                                uint8_t t228 = GM_LD(uint8_t, (((uint8_t *)t225) + (uintptr_t)t227 * 1));
                                uint8_t t229 = (uint8_t)!t228;
                                gm_l59 = t229;
                            } else {
                                gm_l59 = ((uint8_t)0);
                            }
                            uint8_t t230 = gm_l59;
                            gm_l40 = t230;
                            gm_trqfvmjtt4sij t231;
                            gm_f_list_s83jn2q((void *)&t231, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l41 = t231;
                            void * t232 = gm_l38;
                            gm_b16_8 t233 = GM_LD(gm_b16_8, (((uint8_t *)t232) + 32));
                            gm_l42 = t233;
                            gm_l43 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t234 = gm_l43;
                                    uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                    uint8_t t236 = (t234 < t235);
                                    if (!t236) {
                                        goto gm_lb54;
                                    }
                                    {
                                        void * t237 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                        uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                        uint64_t t239 = gm_l43;
                                        {
                                            {
                                                uint32_t t240 = GM_LD(uint32_t, (((uint8_t *)t237) + (uintptr_t)t239 * 4));
                                                gm_l44 = t240;
                                                void * t241 = (void *)((uint8_t *)&F.l41);
                                                uint8_t t242 = gm_l40;
                                                if (t242) {
                                                    void * t243 = gm_l0;
                                                    void * t244 = (void *)(((uint8_t *)t243) + 8);
                                                    void * t245 = gm_l38;
                                                    void * t246 = GM_LD(void *, (((uint8_t *)t245) + 48));
                                                    uint64_t t247 = GM_LD(uint64_t, ((((uint8_t *)t245) + 48) + 8));
                                                    uint32_t t248 = gm_l44;
                                                    if ((uintptr_t)t248 >= (uintptr_t)(t247)) gm_trap_index((uintptr_t)t248, t247, gm_srca29n3fkrpbdt, 102, 47);
                                                    gm_t88rcucg1b7uk t249 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t246) + (uintptr_t)t248 * 40) + 16));
                                                    uint8_t t250 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t244, t249);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l67 = t250;
                                                } else {
                                                    gm_l67 = ((uint8_t)0);
                                                }
                                                uint8_t t251 = gm_l67;
                                                if (t251) {
                                                    uint32_t t252 = gm_l44;
                                                    void * t253 = GM_LD(void *, ((uint8_t *)&F.l26));
                                                    uint64_t t254 = GM_LD(uint64_t, (((uint8_t *)&F.l26) + 8));
                                                    uint64_t t255 = gm_l37;
                                                    if ((uintptr_t)t255 >= (uintptr_t)(t254)) gm_trap_index((uintptr_t)t255, t254, gm_srca29n3fkrpbdt, 102, 76);
                                                    gm_b16_8 t256 = GM_LD(gm_b16_8, (((uint8_t *)t253) + (uintptr_t)t255 * 16));
                                                    uint8_t t257 = 0;
                                                    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t256) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t256))) + i * 4, ((uint8_t *)&t252))) { t257 = 1; break; }
                                                    uint8_t t258 = (uint8_t)(!t257);
                                                    gm_l66 = t258;
                                                } else {
                                                    gm_l66 = ((uint8_t)0);
                                                }
                                                uint8_t t259 = gm_l66;
                                                if (t259) {
                                                    void * t260 = (void *)((uint8_t *)&F.l33);
                                                    uint32_t t261 = gm_l39;
                                                    uint32_t t262 = gm_l44;
                                                    gm_tcc1rq4n1avb2 t263;
                                                    GM_ST(uint32_t, ((uint8_t *)&t263 + 0), t261);
                                                    GM_ST(uint32_t, ((uint8_t *)&t263 + 4), t262);
                                                    gm_tqs5p4n2tq19v t264 = gm_f_get_ag7vhtq(t260, t263);
                                                    gm_l69 = t264;
                                                    {
                                                        {
                                                            uint8_t t265 = (uint8_t)((((uint8_t *)&gm_l69))[1] != 0);
                                                            if (t265) {
                                                                goto gm_lb60;
                                                            }
                                                            gm_l68 = ((uint8_t)1);
                                                            goto gm_lb59;
                                                        }
gm_lb60:;
                                                        {
                                                            gm_l68 = ((uint8_t)0);
                                                            goto gm_lb59;
                                                        }
gm_lb61:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 102, 91);
                                                    }
gm_lb59:;
                                                    uint8_t t266 = gm_l68;
                                                    gm_l65 = t266;
                                                } else {
                                                    gm_l65 = ((uint8_t)0);
                                                }
                                                uint8_t t267 = gm_l65;
                                                gm_b0_1 t268 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t241, t267);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb57;
                                            }
gm_lb58:;
                                            gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 101, 9);
                                        }
gm_lb57:;
                                    }
gm_lb56:;
                                    uint64_t t269 = gm_l43;
                                    uint64_t t270 = (uint64_t)((uint64_t)t269 + (uint64_t)((uint64_t)1ULL));
                                    gm_l43 = t270;
                                }
                            }
gm_lb54:;
                            void * t271 = (void *)((uint8_t *)&F.l34);
                            gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&F.l41));
                            gm_b0_1 t273 = gm_f_push_69vvlrm((void *)NULL, cx, NULL, t271, t272);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb46;
                        }
gm_lb47:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 96, 5);
                    }
gm_lb46:;
                }
gm_lb45:;
                uint64_t t274 = gm_l36;
                uint64_t t275 = (uint64_t)((uint64_t)t274 + (uint64_t)((uint64_t)1ULL));
                gm_l36 = t275;
            }
        }
gm_lb43:;
    }
    {
        gm_l46 = ((uint64_t)0ULL);
        uint64_t t276 = gm_l2;
        gm_l45 = t276;
        {
            for (;;) {
                uint64_t t277 = gm_l46;
                uint64_t t278 = gm_l45;
                uint8_t t279 = (t277 < t278);
                if (!t279) {
                    goto gm_lb62;
                }
                {
                    {
                        {
                            uint64_t t280 = gm_l46;
                            gm_l47 = t280;
                            void * t281 = gm_l1;
                            uint64_t t282 = gm_l47;
                            if (!((uint64_t)(t282) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srca29n3fkrpbdt, 108, 24);
                            uint32_t t283 = (uint32_t)t282;
                            void * t284 = gm_f_func_27r26el((void *)NULL, cx, NULL, t281, t283);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l48 = t284;
                            void * t285 = gm_l48;
                            uint8_t t286 = (uint8_t)(GM_LD(void *, (((uint8_t *)t285) + 152)) != 0);
                            if (t286) {
                                void * t287 = GM_LD(void *, (((uint8_t *)t285) + 152));
                                gm_l49 = t287;
                            } else {
                                goto gm_lb64;
                            }
                            uint64_t t288 = gm_l47;
                            if (!((uint64_t)(t288) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srca29n3fkrpbdt, 110, 19);
                            uint32_t t289 = (uint32_t)t288;
                            gm_l50 = t289;
                            gm_trqfvmjtt4sij t290;
                            gm_f_list_frr0ceh((void *)&t290, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l51 = t290;
                            void * t291 = gm_l49;
                            void * t292 = (void *)((uint8_t *)&F.l51);
                            gm_b0_1 t293 = gm_f_direct_calls_tgjq7k6((void *)NULL, cx, NULL, t291, t292);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t294 = GM_LD(gm_b16_8, ((uint8_t *)&F.l51));
                            gm_l52 = t294;
                            gm_l53 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t295 = gm_l53;
                                    uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                    uint8_t t297 = (t295 < t296);
                                    if (!t297) {
                                        goto gm_lb67;
                                    }
                                    {
                                        void * t298 = GM_LD(void *, ((uint8_t *)&gm_l52));
                                        uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                        uint64_t t300 = gm_l53;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l54), (((uint8_t *)t298) + (uintptr_t)t300 * 24), 24);
                                                void * t301 = GM_LD(void *, ((uint8_t *)&F.l34));
                                                uint64_t t302 = GM_LD(uint64_t, (((uint8_t *)&F.l34) + 8));
                                                uint32_t t303 = GM_LD(uint32_t, ((uint8_t *)&gm_l54));
                                                if ((uintptr_t)t303 >= (uintptr_t)(t302)) gm_trap_index((uintptr_t)t303, t302, gm_srca29n3fkrpbdt, 114, 20);
                                                gm_b16_8 t304 = GM_LD(gm_b16_8, (((uint8_t *)t301) + (uintptr_t)t303 * 16));
                                                gm_l55 = t304;
                                                gm_l57 = ((uint64_t)0ULL);
                                                uint64_t t305 = GM_LD(uint64_t, ((((uint8_t *)&gm_l54) + 8) + 8));
                                                gm_l56 = t305;
                                                {
                                                    for (;;) {
                                                        uint64_t t306 = gm_l57;
                                                        uint64_t t307 = gm_l56;
                                                        uint8_t t308 = (t306 < t307);
                                                        if (!t308) {
                                                            goto gm_lb72;
                                                        }
                                                        {
                                                            {
                                                                {
                                                                    uint64_t t309 = gm_l57;
                                                                    gm_l58 = t309;
                                                                    {
                                                                        {
                                                                            uint64_t t310 = gm_l58;
                                                                            uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                            uint8_t t312 = (t310 < t311);
                                                                            if (!t312) {
                                                                                goto gm_lb78;
                                                                            }
                                                                            void * t313 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                                                            uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                            uint64_t t315 = gm_l58;
                                                                            uint8_t t316 = GM_LD(uint8_t, (((uint8_t *)t313) + (uintptr_t)t315 * 1));
                                                                            if (!t316) {
                                                                                goto gm_lb78;
                                                                            }
                                                                            void * t317 = gm_l0;
                                                                            uint32_t t318 = gm_l50;
                                                                            void * t319 = GM_LD(void *, (((uint8_t *)&gm_l54) + 8));
                                                                            uint64_t t320 = GM_LD(uint64_t, ((((uint8_t *)&gm_l54) + 8) + 8));
                                                                            uint64_t t321 = gm_l58;
                                                                            void * t322 = (void *)(((uint8_t *)t319) + (uintptr_t)t321 * 88);
                                                                            void * t323 = GM_LD(void *, ((uint8_t *)&F.l26));
                                                                            uint64_t t324 = GM_LD(uint64_t, (((uint8_t *)&F.l26) + 8));
                                                                            uint64_t t325 = gm_l47;
                                                                            if ((uintptr_t)t325 >= (uintptr_t)(t324)) gm_trap_index((uintptr_t)t325, t324, gm_srca29n3fkrpbdt, 116, 85);
                                                                            gm_b16_8 t326 = GM_LD(gm_b16_8, (((uint8_t *)t323) + (uintptr_t)t325 * 16));
                                                                            gm_b16_8 t327 = GM_LD(gm_b16_8, ((uint8_t *)&t326));
                                                                            void * t328 = (void *)((uint8_t *)&F.l33);
                                                                            uint8_t t329 = gm_f_steady_arg_7904qej(t317, t318, t322, t327, t328);
                                                                            uint8_t t330 = (uint8_t)!t329;
                                                                            if (!t330) {
                                                                                goto gm_lb78;
                                                                            }
                                                                            void * t331 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                                                            uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                            uint64_t t333 = gm_l58;
                                                                            GM_ST(uint8_t, (((uint8_t *)t331) + (uintptr_t)t333 * 1), ((uint8_t)0));
                                                                            goto gm_lb77;
                                                                        }
gm_lb78:;
                                                                    }
gm_lb77:;
                                                                    goto gm_lb75;
                                                                }
gm_lb76:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 115, 13);
                                                            }
gm_lb75:;
                                                        }
gm_lb74:;
                                                        uint64_t t334 = gm_l57;
                                                        uint64_t t335 = (uint64_t)((uint64_t)t334 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l57 = t335;
                                                    }
                                                }
gm_lb72:;
                                                goto gm_lb70;
                                            }
gm_lb71:;
                                            gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 113, 9);
                                        }
gm_lb70:;
                                    }
gm_lb69:;
                                    uint64_t t336 = gm_l53;
                                    uint64_t t337 = (uint64_t)((uint64_t)t336 + (uint64_t)((uint64_t)1ULL));
                                    gm_l53 = t337;
                                }
                            }
gm_lb67:;
                            goto gm_lb65;
                        }
gm_lb66:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 107, 5);
                    }
gm_lb65:;
                }
gm_lb64:;
                uint64_t t338 = gm_l46;
                uint64_t t339 = (uint64_t)((uint64_t)t338 + (uint64_t)((uint64_t)1ULL));
                gm_l46 = t339;
            }
        }
gm_lb62:;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l34), 40);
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
__attribute__((aligned(4))) void gm_f_compute_steady_c2v2ffl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_compute_steady_c2v2ffl F;
    void * gm_l0; /* g */
    void * gm_l1; /* prog */
    uint64_t gm_l2; /* n */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    void * gm_l9; /* d */
    void * gm_l10; /* b */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    void * gm_l15; /* x */
    void * gm_l16; /* cell */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    void * gm_l20; /* cell */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint32_t gm_l23; /* f */
    uint32_t gm_l24; /* h */
    uint8_t gm_l25; /* debug_info */
    uint64_t gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* i */
    void * gm_l31; /* d */
    void * gm_l32; /* b */
    uint64_t gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* i */
    void * gm_l38; /* d */
    uint32_t gm_l39; /* f */
    uint8_t gm_l40; /* eligible */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint32_t gm_l44; /* p */
    uint64_t gm_l45; /* <tmp> */
    uint64_t gm_l46; /* <tmp> */
    uint64_t gm_l47; /* i */
    void * gm_l48; /* d */
    void * gm_l49; /* b */
    uint32_t gm_l50; /* caller */
    gm_b16_8 gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    gm_tiilmfd16v3fc gm_l54; /* c */
    gm_b16_8 gm_l55; /* row */
    uint64_t gm_l56; /* <tmp> */
    uint64_t gm_l57; /* <tmp> */
    uint64_t gm_l58; /* k */
    GM_STACK_CHECK(&F, 2554u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l59;
    uint8_t gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    uint8_t gm_l67;
    uint8_t gm_l68;
    gm_tqs5p4n2tq19v gm_l69;
    {
        void * t80 = gm_l0;
        void * t81 = GM_LD(void *, ((uint8_t *)t80));
        gm_l1 = t81;
        void * t82 = gm_l1;
        uint64_t t83 = gm_f_fn_count_6p6ta6u(t82);
        gm_l2 = t83;
        gm_trqfvmjtt4sij t84;
        gm_f_list_s83jn2q_sso7d0d((void *)&t84, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t84;
        gm_l5 = ((uint64_t)0ULL);
        uint64_t t85 = gm_l2;
        gm_l4 = t85;
        {
            for (;;) {
                uint64_t t86 = gm_l5;
                uint64_t t87 = gm_l4;
                uint8_t t88 = (t86 < t87);
                if (!t88) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            void * t89 = (void *)((uint8_t *)&F.l3);
                            gm_b0_1 t90 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t89, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 70, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t91 = gm_l5;
                uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t92;
            }
        }
gm_lb1:;
        gm_l7 = ((uint64_t)0ULL);
        uint64_t t93 = gm_l2;
        gm_l6 = t93;
        {
            for (;;) {
                uint64_t t94 = gm_l7;
                uint64_t t95 = gm_l6;
                uint8_t t96 = (t94 < t95);
                if (!t96) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t97 = gm_l7;
                            gm_l8 = t97;
                            void * t98 = gm_l1;
                            uint64_t t99 = gm_l8;
                            if (!((uint64_t)(t99) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srca29n3fkrpbdt, 72, 24);
                            uint32_t t100 = (uint32_t)t99;
                            void * t101 = gm_f_func_27r26el_sso7d0d((void *)NULL, cx, NULL, t98, t100);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l9 = t101;
                            {
                                {
                                    void * t102 = gm_l9;
                                    uint8_t t103 = (uint8_t)(GM_LD(void *, (((uint8_t *)t102) + 152)) != 0);
                                    if (!t103) {
                                        goto gm_lb12;
                                    }
                                    void * t104 = GM_LD(void *, (((uint8_t *)t102) + 152));
                                    gm_l10 = t104;
                                    void * t105 = gm_l10;
                                    gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                                    gm_f_fn_refs_tvld7g2(t105, t106);
                                    goto gm_lb11;
                                }
gm_lb12:;
                            }
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 71, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t107 = gm_l7;
                uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
                gm_l7 = t108;
            }
        }
gm_lb6:;
        gm_ti1pf1a08scv7 t109;
        gm_f_hash_map_l12of40_sso7d0d((void *)&t109, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t109;
    }
    {
        void * t110 = gm_l1;
        void * t111 = GM_LD(void *, ((uint8_t *)t110));
        gm_b16_8 t112 = GM_LD(gm_b16_8, (((uint8_t *)t111) + 2280));
        gm_l12 = t112;
        gm_l13 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t113 = gm_l13;
                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint8_t t115 = (t113 < t114);
                if (!t115) {
                    goto gm_lb13;
                }
                {
                    void * t116 = GM_LD(void *, ((uint8_t *)&gm_l12));
                    uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint64_t t118 = gm_l13;
                    {
                        {
                            memmove(((uint8_t *)&F.l14), (((uint8_t *)t116) + (uintptr_t)t118 * 88), 88);
                            {
                                {
                                    uint8_t t119 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l14) + 64)) != 0);
                                    if (!t119) {
                                        goto gm_lb19;
                                    }
                                    void * t120 = GM_LD(void *, (((uint8_t *)&F.l14) + 64));
                                    gm_l15 = t120;
                                    void * t121 = gm_l15;
                                    gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                                    gm_f_fn_refs_tvld7g2(t121, t122);
                                    goto gm_lb18;
                                }
gm_lb19:;
                            }
gm_lb18:;
                            {
                                {
                                    uint8_t t123 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l14) + 80)) != 0);
                                    if (!t123) {
                                        goto gm_lb21;
                                    }
                                    void * t124 = GM_LD(void *, (((uint8_t *)&F.l14) + 80));
                                    gm_l16 = t124;
                                    void * t125 = gm_l16;
                                    gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                                    void * t127 = (void *)((uint8_t *)&F.l11);
                                    gm_b0_1 t128 = gm_f_value_fn_refs_jv5jhbq_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)t125)), t126, t127);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb20;
                                }
gm_lb21:;
                            }
gm_lb20:;
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 76, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t129 = gm_l13;
                uint64_t t130 = (uint64_t)((uint64_t)t129 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t130;
            }
        }
gm_lb13:;
        void * t131 = gm_l1;
        void * t132 = GM_LD(void *, ((uint8_t *)t131));
        gm_b16_8 t133 = GM_LD(gm_b16_8, (((uint8_t *)t132) + 1752));
        gm_l17 = t133;
        gm_l18 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t134 = gm_l18;
                uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint8_t t136 = (t134 < t135);
                if (!t136) {
                    goto gm_lb22;
                }
                {
                    void * t137 = GM_LD(void *, ((uint8_t *)&gm_l17));
                    uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint64_t t139 = gm_l18;
                    {
                        {
                            memmove(((uint8_t *)&F.l19), (((uint8_t *)t137) + (uintptr_t)t139 * 104), 104);
                            {
                                {
                                    uint8_t t140 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l19) + 96)) != 0);
                                    if (!t140) {
                                        goto gm_lb28;
                                    }
                                    void * t141 = GM_LD(void *, (((uint8_t *)&F.l19) + 96));
                                    gm_l20 = t141;
                                    void * t142 = gm_l20;
                                    gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                                    void * t144 = (void *)((uint8_t *)&F.l11);
                                    gm_b0_1 t145 = gm_f_value_fn_refs_jv5jhbq_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)t142)), t143, t144);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb27;
                                }
gm_lb28:;
                            }
gm_lb27:;
                            goto gm_lb25;
                        }
gm_lb26:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 80, 5);
                    }
gm_lb25:;
                }
gm_lb24:;
                uint64_t t146 = gm_l18;
                uint64_t t147 = (uint64_t)((uint64_t)t146 + (uint64_t)((uint64_t)1ULL));
                gm_l18 = t147;
            }
        }
gm_lb22:;
    }
    {
        void * t148 = gm_l1;
        void * t149 = GM_LD(void *, ((uint8_t *)t148));
        gm_b16_8 t150 = GM_LD(gm_b16_8, (((uint8_t *)t149) + 1032));
        gm_l21 = t150;
        gm_l22 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t151 = gm_l22;
                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                uint8_t t153 = (t151 < t152);
                if (!t153) {
                    goto gm_lb29;
                }
                {
                    void * t154 = GM_LD(void *, ((uint8_t *)&gm_l21));
                    uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                    uint64_t t156 = gm_l22;
                    {
                        {
                            uint32_t t157 = GM_LD(uint32_t, (((uint8_t *)t154) + (uintptr_t)t156 * 4));
                            gm_l23 = t157;
                            void * t158 = GM_LD(void *, ((uint8_t *)&F.l3));
                            uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                            uint32_t t160 = gm_l23;
                            if ((uintptr_t)t160 >= (uintptr_t)(t159)) gm_trap_index((uintptr_t)t160, t159, gm_srca29n3fkrpbdt, 83, 34);
                            GM_ST(uint8_t, (((uint8_t *)t158) + (uintptr_t)t160 * 1), ((uint8_t)1));
                            goto gm_lb32;
                        }
gm_lb33:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 83, 5);
                    }
gm_lb32:;
                }
gm_lb31:;
                uint64_t t161 = gm_l22;
                uint64_t t162 = (uint64_t)((uint64_t)t161 + (uint64_t)((uint64_t)1ULL));
                gm_l22 = t162;
            }
        }
gm_lb29:;
        {
            {
                void * t163 = gm_l1;
                void * t164 = GM_LD(void *, ((uint8_t *)t163));
                uint8_t t165 = (uint8_t)(((((uint8_t *)t164) + 1072))[4] != 0);
                if (!t165) {
                    goto gm_lb35;
                }
                uint32_t t166 = GM_LD(uint32_t, (((uint8_t *)t164) + 1072));
                gm_l24 = t166;
                void * t167 = GM_LD(void *, ((uint8_t *)&F.l3));
                uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                uint32_t t169 = gm_l24;
                if ((uintptr_t)t169 >= (uintptr_t)(t168)) gm_trap_index((uintptr_t)t169, t168, gm_srca29n3fkrpbdt, 84, 32);
                GM_ST(uint8_t, (((uint8_t *)t167) + (uintptr_t)t169 * 1), ((uint8_t)1));
                goto gm_lb34;
            }
gm_lb35:;
        }
gm_lb34:;
        void * t170 = gm_l0;
        uint8_t t171 = GM_LD(uint8_t, ((((uint8_t *)t170) + 1240) + 3));
        gm_l25 = t171;
        gm_trqfvmjtt4sij t172;
        gm_f_list_r8qc0er_sso7d0d((void *)&t172, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l26 = t172;
        gm_l28 = ((uint64_t)0ULL);
        uint64_t t173 = gm_l2;
        gm_l27 = t173;
        {
            for (;;) {
                uint64_t t174 = gm_l28;
                uint64_t t175 = gm_l27;
                uint8_t t176 = (t174 < t175);
                if (!t176) {
                    goto gm_lb36;
                }
                {
                    {
                        {
                            uint64_t t177 = gm_l28;
                            gm_l29 = t177;
                            gm_trqfvmjtt4sij t178;
                            gm_f_list_go2qg0b_sso7d0d((void *)&t178, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l30 = t178;
                            void * t179 = gm_l1;
                            uint64_t t180 = gm_l29;
                            if (!((uint64_t)(t180) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srca29n3fkrpbdt, 90, 24);
                            uint32_t t181 = (uint32_t)t180;
                            void * t182 = gm_f_func_27r26el_sso7d0d((void *)NULL, cx, NULL, t179, t181);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l31 = t182;
                            {
                                {
                                    void * t183 = gm_l31;
                                    uint8_t t184 = (uint8_t)(GM_LD(void *, (((uint8_t *)t183) + 152)) != 0);
                                    if (!t184) {
                                        goto gm_lb42;
                                    }
                                    void * t185 = GM_LD(void *, (((uint8_t *)t183) + 152));
                                    gm_l32 = t185;
                                    void * t186 = gm_l0;
                                    void * t187 = gm_l32;
                                    void * t188 = (void *)((uint8_t *)&F.l30);
                                    gm_b0_1 t189 = gm_f_mutated_locals_tltgkrt_sso7d0d((void *)NULL, cx, NULL, t186, t187, t188);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb41;
                                }
gm_lb42:;
                            }
gm_lb41:;
                            void * t190 = (void *)((uint8_t *)&F.l26);
                            gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
                            gm_b0_1 t192 = gm_f_push_o6sr5eu_sso7d0d((void *)NULL, cx, NULL, t190, t191);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb39;
                        }
gm_lb40:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 88, 5);
                    }
gm_lb39:;
                }
gm_lb38:;
                uint64_t t193 = gm_l28;
                uint64_t t194 = (uint64_t)((uint64_t)t193 + (uint64_t)((uint64_t)1ULL));
                gm_l28 = t194;
            }
        }
gm_lb36:;
    }
    {
        void * t195 = gm_l0;
        gm_ti1pf1a08scv7 t196;
        gm_f_captured_locals_glsvloj_sso7d0d((void *)&t196, (void *)NULL, cx, NULL, t195);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l33 = t196;
        gm_trqfvmjtt4sij t197;
        gm_f_list_72a1c0b_sso7d0d((void *)&t197, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l34 = t197;
        gm_l36 = ((uint64_t)0ULL);
        uint64_t t198 = gm_l2;
        gm_l35 = t198;
        {
            for (;;) {
                uint64_t t199 = gm_l36;
                uint64_t t200 = gm_l35;
                uint8_t t201 = (t199 < t200);
                if (!t201) {
                    goto gm_lb43;
                }
                {
                    {
                        {
                            uint64_t t202 = gm_l36;
                            gm_l37 = t202;
                            void * t203 = gm_l1;
                            uint64_t t204 = gm_l37;
                            if (!((uint64_t)(t204) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srca29n3fkrpbdt, 97, 24);
                            uint32_t t205 = (uint32_t)t204;
                            void * t206 = gm_f_func_27r26el_sso7d0d((void *)NULL, cx, NULL, t203, t205);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l38 = t206;
                            uint64_t t207 = gm_l37;
                            if (!((uint64_t)(t207) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srca29n3fkrpbdt, 98, 14);
                            uint32_t t208 = (uint32_t)t207;
                            gm_l39 = t208;
                            uint8_t t209 = gm_l25;
                            uint8_t t210 = (uint8_t)!t209;
                            if (t210) {
                                void * t211 = gm_l38;
                                gm_tq9qng821udh4 t212 = GM_LD(gm_tq9qng821udh4, (((uint8_t *)t211) + 96));
                                uint8_t t213 = GM_LD(uint8_t, (((uint8_t *)&t212) + 0));
                                uint8_t t214 = (uint8_t)((t213 == ((uint8_t)0ULL)));
                                gm_tq9qng821udh4 t215;
                                memset(&t215, 0, sizeof t215);
                                GM_ST(uint8_t, ((uint8_t *)&t215 + 0), ((uint8_t)0ULL));
                                gm_l62 = t214;
                            } else {
                                gm_l62 = ((uint8_t)0);
                            }
                            uint8_t t216 = gm_l62;
                            if (t216) {
                                void * t217 = gm_l38;
                                {
                                    {
                                        uint8_t t218 = (uint8_t)(((((uint8_t *)t217) + 88))[4] != 0);
                                        if (t218) {
                                            goto gm_lb49;
                                        }
                                        gm_l63 = ((uint8_t)1);
                                        goto gm_lb48;
                                    }
gm_lb49:;
                                    {
                                        gm_l63 = ((uint8_t)0);
                                        goto gm_lb48;
                                    }
gm_lb50:;
                                    gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 99, 61);
                                }
gm_lb48:;
                                uint8_t t219 = gm_l63;
                                gm_l61 = t219;
                            } else {
                                gm_l61 = ((uint8_t)0);
                            }
                            uint8_t t220 = gm_l61;
                            if (t220) {
                                void * t221 = gm_l38;
                                {
                                    {
                                        uint8_t t222 = (uint8_t)(GM_LD(void *, (((uint8_t *)t221) + 152)) != 0);
                                        if (t222) {
                                            goto gm_lb52;
                                        }
                                        gm_l64 = ((uint8_t)0);
                                        goto gm_lb51;
                                    }
gm_lb52:;
                                    {
                                        gm_l64 = ((uint8_t)1);
                                        goto gm_lb51;
                                    }
gm_lb53:;
                                    gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 99, 82);
                                }
gm_lb51:;
                                uint8_t t223 = gm_l64;
                                gm_l60 = t223;
                            } else {
                                gm_l60 = ((uint8_t)0);
                            }
                            uint8_t t224 = gm_l60;
                            if (t224) {
                                void * t225 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint64_t t227 = gm_l37;
                                if ((uintptr_t)t227 >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)t227, t226, gm_srca29n3fkrpbdt, 99, 109);
                                uint8_t t228 = GM_LD(uint8_t, (((uint8_t *)t225) + (uintptr_t)t227 * 1));
                                uint8_t t229 = (uint8_t)!t228;
                                gm_l59 = t229;
                            } else {
                                gm_l59 = ((uint8_t)0);
                            }
                            uint8_t t230 = gm_l59;
                            gm_l40 = t230;
                            gm_trqfvmjtt4sij t231;
                            gm_f_list_s83jn2q_sso7d0d((void *)&t231, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l41 = t231;
                            void * t232 = gm_l38;
                            gm_b16_8 t233 = GM_LD(gm_b16_8, (((uint8_t *)t232) + 32));
                            gm_l42 = t233;
                            gm_l43 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t234 = gm_l43;
                                    uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                    uint8_t t236 = (t234 < t235);
                                    if (!t236) {
                                        goto gm_lb54;
                                    }
                                    {
                                        void * t237 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                        uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                        uint64_t t239 = gm_l43;
                                        {
                                            {
                                                uint32_t t240 = GM_LD(uint32_t, (((uint8_t *)t237) + (uintptr_t)t239 * 4));
                                                gm_l44 = t240;
                                                void * t241 = (void *)((uint8_t *)&F.l41);
                                                uint8_t t242 = gm_l40;
                                                if (t242) {
                                                    void * t243 = gm_l0;
                                                    void * t244 = (void *)(((uint8_t *)t243) + 8);
                                                    void * t245 = gm_l38;
                                                    void * t246 = GM_LD(void *, (((uint8_t *)t245) + 48));
                                                    uint64_t t247 = GM_LD(uint64_t, ((((uint8_t *)t245) + 48) + 8));
                                                    uint32_t t248 = gm_l44;
                                                    if ((uintptr_t)t248 >= (uintptr_t)(t247)) gm_trap_index((uintptr_t)t248, t247, gm_srca29n3fkrpbdt, 102, 47);
                                                    gm_t88rcucg1b7uk t249 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t246) + (uintptr_t)t248 * 40) + 16));
                                                    uint8_t t250 = gm_f_by_ref_fi0o860_sso7d0d((void *)NULL, cx, NULL, t244, t249);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l67 = t250;
                                                } else {
                                                    gm_l67 = ((uint8_t)0);
                                                }
                                                uint8_t t251 = gm_l67;
                                                if (t251) {
                                                    uint32_t t252 = gm_l44;
                                                    void * t253 = GM_LD(void *, ((uint8_t *)&F.l26));
                                                    uint64_t t254 = GM_LD(uint64_t, (((uint8_t *)&F.l26) + 8));
                                                    uint64_t t255 = gm_l37;
                                                    if ((uintptr_t)t255 >= (uintptr_t)(t254)) gm_trap_index((uintptr_t)t255, t254, gm_srca29n3fkrpbdt, 102, 76);
                                                    gm_b16_8 t256 = GM_LD(gm_b16_8, (((uint8_t *)t253) + (uintptr_t)t255 * 16));
                                                    uint8_t t257 = 0;
                                                    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t256) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t256))) + i * 4, ((uint8_t *)&t252))) { t257 = 1; break; }
                                                    uint8_t t258 = (uint8_t)(!t257);
                                                    gm_l66 = t258;
                                                } else {
                                                    gm_l66 = ((uint8_t)0);
                                                }
                                                uint8_t t259 = gm_l66;
                                                if (t259) {
                                                    void * t260 = (void *)((uint8_t *)&F.l33);
                                                    uint32_t t261 = gm_l39;
                                                    uint32_t t262 = gm_l44;
                                                    gm_tcc1rq4n1avb2 t263;
                                                    GM_ST(uint32_t, ((uint8_t *)&t263 + 0), t261);
                                                    GM_ST(uint32_t, ((uint8_t *)&t263 + 4), t262);
                                                    gm_tqs5p4n2tq19v t264 = gm_f_get_ag7vhtq(t260, t263);
                                                    gm_l69 = t264;
                                                    {
                                                        {
                                                            uint8_t t265 = (uint8_t)((((uint8_t *)&gm_l69))[1] != 0);
                                                            if (t265) {
                                                                goto gm_lb60;
                                                            }
                                                            gm_l68 = ((uint8_t)1);
                                                            goto gm_lb59;
                                                        }
gm_lb60:;
                                                        {
                                                            gm_l68 = ((uint8_t)0);
                                                            goto gm_lb59;
                                                        }
gm_lb61:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 102, 91);
                                                    }
gm_lb59:;
                                                    uint8_t t266 = gm_l68;
                                                    gm_l65 = t266;
                                                } else {
                                                    gm_l65 = ((uint8_t)0);
                                                }
                                                uint8_t t267 = gm_l65;
                                                gm_b0_1 t268 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t241, t267);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb57;
                                            }
gm_lb58:;
                                            gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 101, 9);
                                        }
gm_lb57:;
                                    }
gm_lb56:;
                                    uint64_t t269 = gm_l43;
                                    uint64_t t270 = (uint64_t)((uint64_t)t269 + (uint64_t)((uint64_t)1ULL));
                                    gm_l43 = t270;
                                }
                            }
gm_lb54:;
                            void * t271 = (void *)((uint8_t *)&F.l34);
                            gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&F.l41));
                            gm_b0_1 t273 = gm_f_push_69vvlrm_sso7d0d((void *)NULL, cx, NULL, t271, t272);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb46;
                        }
gm_lb47:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 96, 5);
                    }
gm_lb46:;
                }
gm_lb45:;
                uint64_t t274 = gm_l36;
                uint64_t t275 = (uint64_t)((uint64_t)t274 + (uint64_t)((uint64_t)1ULL));
                gm_l36 = t275;
            }
        }
gm_lb43:;
    }
    {
        gm_l46 = ((uint64_t)0ULL);
        uint64_t t276 = gm_l2;
        gm_l45 = t276;
        {
            for (;;) {
                uint64_t t277 = gm_l46;
                uint64_t t278 = gm_l45;
                uint8_t t279 = (t277 < t278);
                if (!t279) {
                    goto gm_lb62;
                }
                {
                    {
                        {
                            uint64_t t280 = gm_l46;
                            gm_l47 = t280;
                            void * t281 = gm_l1;
                            uint64_t t282 = gm_l47;
                            if (!((uint64_t)(t282) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srca29n3fkrpbdt, 108, 24);
                            uint32_t t283 = (uint32_t)t282;
                            void * t284 = gm_f_func_27r26el_sso7d0d((void *)NULL, cx, NULL, t281, t283);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l48 = t284;
                            void * t285 = gm_l48;
                            uint8_t t286 = (uint8_t)(GM_LD(void *, (((uint8_t *)t285) + 152)) != 0);
                            if (t286) {
                                void * t287 = GM_LD(void *, (((uint8_t *)t285) + 152));
                                gm_l49 = t287;
                            } else {
                                goto gm_lb64;
                            }
                            uint64_t t288 = gm_l47;
                            if (!((uint64_t)(t288) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srca29n3fkrpbdt, 110, 19);
                            uint32_t t289 = (uint32_t)t288;
                            gm_l50 = t289;
                            gm_trqfvmjtt4sij t290;
                            gm_f_list_frr0ceh_sso7d0d((void *)&t290, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l51 = t290;
                            void * t291 = gm_l49;
                            void * t292 = (void *)((uint8_t *)&F.l51);
                            gm_b0_1 t293 = gm_f_direct_calls_tgjq7k6_sso7d0d((void *)NULL, cx, NULL, t291, t292);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t294 = GM_LD(gm_b16_8, ((uint8_t *)&F.l51));
                            gm_l52 = t294;
                            gm_l53 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t295 = gm_l53;
                                    uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                    uint8_t t297 = (t295 < t296);
                                    if (!t297) {
                                        goto gm_lb67;
                                    }
                                    {
                                        void * t298 = GM_LD(void *, ((uint8_t *)&gm_l52));
                                        uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                        uint64_t t300 = gm_l53;
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l54), (((uint8_t *)t298) + (uintptr_t)t300 * 24), 24);
                                                void * t301 = GM_LD(void *, ((uint8_t *)&F.l34));
                                                uint64_t t302 = GM_LD(uint64_t, (((uint8_t *)&F.l34) + 8));
                                                uint32_t t303 = GM_LD(uint32_t, ((uint8_t *)&gm_l54));
                                                if ((uintptr_t)t303 >= (uintptr_t)(t302)) gm_trap_index((uintptr_t)t303, t302, gm_srca29n3fkrpbdt, 114, 20);
                                                gm_b16_8 t304 = GM_LD(gm_b16_8, (((uint8_t *)t301) + (uintptr_t)t303 * 16));
                                                gm_l55 = t304;
                                                gm_l57 = ((uint64_t)0ULL);
                                                uint64_t t305 = GM_LD(uint64_t, ((((uint8_t *)&gm_l54) + 8) + 8));
                                                gm_l56 = t305;
                                                {
                                                    for (;;) {
                                                        uint64_t t306 = gm_l57;
                                                        uint64_t t307 = gm_l56;
                                                        uint8_t t308 = (t306 < t307);
                                                        if (!t308) {
                                                            goto gm_lb72;
                                                        }
                                                        {
                                                            {
                                                                {
                                                                    uint64_t t309 = gm_l57;
                                                                    gm_l58 = t309;
                                                                    {
                                                                        {
                                                                            uint64_t t310 = gm_l58;
                                                                            uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                            uint8_t t312 = (t310 < t311);
                                                                            if (!t312) {
                                                                                goto gm_lb78;
                                                                            }
                                                                            void * t313 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                                                            uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                            uint64_t t315 = gm_l58;
                                                                            uint8_t t316 = GM_LD(uint8_t, (((uint8_t *)t313) + (uintptr_t)t315 * 1));
                                                                            if (!t316) {
                                                                                goto gm_lb78;
                                                                            }
                                                                            void * t317 = gm_l0;
                                                                            uint32_t t318 = gm_l50;
                                                                            void * t319 = GM_LD(void *, (((uint8_t *)&gm_l54) + 8));
                                                                            uint64_t t320 = GM_LD(uint64_t, ((((uint8_t *)&gm_l54) + 8) + 8));
                                                                            uint64_t t321 = gm_l58;
                                                                            void * t322 = (void *)(((uint8_t *)t319) + (uintptr_t)t321 * 88);
                                                                            void * t323 = GM_LD(void *, ((uint8_t *)&F.l26));
                                                                            uint64_t t324 = GM_LD(uint64_t, (((uint8_t *)&F.l26) + 8));
                                                                            uint64_t t325 = gm_l47;
                                                                            if ((uintptr_t)t325 >= (uintptr_t)(t324)) gm_trap_index((uintptr_t)t325, t324, gm_srca29n3fkrpbdt, 116, 85);
                                                                            gm_b16_8 t326 = GM_LD(gm_b16_8, (((uint8_t *)t323) + (uintptr_t)t325 * 16));
                                                                            gm_b16_8 t327 = GM_LD(gm_b16_8, ((uint8_t *)&t326));
                                                                            void * t328 = (void *)((uint8_t *)&F.l33);
                                                                            uint8_t t329 = gm_f_steady_arg_7904qej(t317, t318, t322, t327, t328);
                                                                            uint8_t t330 = (uint8_t)!t329;
                                                                            if (!t330) {
                                                                                goto gm_lb78;
                                                                            }
                                                                            void * t331 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                                                            uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                            uint64_t t333 = gm_l58;
                                                                            GM_ST(uint8_t, (((uint8_t *)t331) + (uintptr_t)t333 * 1), ((uint8_t)0));
                                                                            goto gm_lb77;
                                                                        }
gm_lb78:;
                                                                    }
gm_lb77:;
                                                                    goto gm_lb75;
                                                                }
gm_lb76:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 115, 13);
                                                            }
gm_lb75:;
                                                        }
gm_lb74:;
                                                        uint64_t t334 = gm_l57;
                                                        uint64_t t335 = (uint64_t)((uint64_t)t334 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l57 = t335;
                                                    }
                                                }
gm_lb72:;
                                                goto gm_lb70;
                                            }
gm_lb71:;
                                            gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 113, 9);
                                        }
gm_lb70:;
                                    }
gm_lb69:;
                                    uint64_t t336 = gm_l53;
                                    uint64_t t337 = (uint64_t)((uint64_t)t336 + (uint64_t)((uint64_t)1ULL));
                                    gm_l53 = t337;
                                }
                            }
gm_lb67:;
                            goto gm_lb65;
                        }
gm_lb66:;
                        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 107, 5);
                    }
gm_lb65:;
                }
gm_lb64:;
                uint64_t t338 = gm_l46;
                uint64_t t339 = (uint64_t)((uint64_t)t338 + (uint64_t)((uint64_t)1ULL));
                gm_l46 = t339;
            }
        }
gm_lb62:;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l34), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_direct_calls_tgjq7k6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_direct_calls_tgjq7k6 F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l3; /* args */
    uint32_t gm_l4; /* f */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    {
        {
            void * t6 = gm_l0;
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)35ULL));
            if (!t8) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l2), ((((uint8_t *)t6) + 8) + 8), 40);
            gm_b16_8 t9 = GM_LD(gm_b16_8, (((((uint8_t *)t6) + 8) + 8) + 40));
            gm_l3 = t9;
            {
                {
                    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
                    if (!t11) {
                        goto gm_lb4;
                    }
                    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
                    gm_l4 = t12;
                    void * t13 = F.l1;
                    uint32_t t14 = gm_l4;
                    gm_b16_8 t15 = gm_l3;
                    gm_tiilmfd16v3fc t16;
                    GM_ST(uint32_t, (uint8_t *)&t16 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t16 + 0), t14);
                    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 8), t15);
                    gm_b0_1 t17 = gm_f_push_f8cmgo9((void *)NULL, cx, NULL, t13, &t16);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t18 = gm_l0;
    gm_closure t19 = ((gm_closure){(void *)gm_f_fn_n1u7600, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t18, t19);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_direct_calls_tgjq7k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_direct_calls_tgjq7k6 F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l3; /* args */
    uint32_t gm_l4; /* f */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    {
        {
            void * t6 = gm_l0;
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)35ULL));
            if (!t8) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l2), ((((uint8_t *)t6) + 8) + 8), 40);
            gm_b16_8 t9 = GM_LD(gm_b16_8, (((((uint8_t *)t6) + 8) + 8) + 40));
            gm_l3 = t9;
            {
                {
                    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
                    if (!t11) {
                        goto gm_lb4;
                    }
                    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
                    gm_l4 = t12;
                    void * t13 = F.l1;
                    uint32_t t14 = gm_l4;
                    gm_b16_8 t15 = gm_l3;
                    gm_tiilmfd16v3fc t16;
                    GM_ST(uint32_t, (uint8_t *)&t16 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t16 + 0), t14);
                    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 8), t15);
                    gm_b0_1 t17 = gm_f_push_f8cmgo9_sso7d0d((void *)NULL, cx, NULL, t13, &t16);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t18 = gm_l0;
    gm_closure t19 = ((gm_closure){(void *)gm_f_fn_n1u7600, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t18, t19);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_8e5a7v7(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_bf6th1o(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_bf6th1o F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 62u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    gm_t9805qtonbsag gm_l3;
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&((struct gm_fr_pure_expr_fee5b14 *)((&F.h)->up))->l2));
    if (t5) {
        void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_pure_expr_fee5b14 *)((&F.h)->up))->l0));
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        void * t9 = gm_l0;
        gm_t9805qtonbsag t10 = gm_f_root_local_40frg7f(t8, t9);
        gm_l3 = t10;
        {
            {
                uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
                if (t11) {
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
            gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 168, 78);
        }
gm_lb1:;
        uint8_t t12 = gm_l2;
        gm_l1 = t12;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t13 = gm_l1;
    GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_pure_expr_fee5b14 *)((&F.h)->up))->l2), t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_d7ocfqb(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_d7ocfqb F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 62u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    gm_t9805qtonbsag gm_l3;
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&((struct gm_fr_pure_expr_fee5b14 *)((&F.h)->up))->l2));
    if (t5) {
        void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_pure_expr_fee5b14 *)((&F.h)->up))->l0));
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        void * t9 = gm_l0;
        gm_t9805qtonbsag t10 = gm_f_root_local_40frg7f(t8, t9);
        gm_l3 = t10;
        {
            {
                uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
                if (t11) {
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
            gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 167, 74);
        }
gm_lb1:;
        uint8_t t12 = gm_l2;
        gm_l1 = t12;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t13 = gm_l1;
    GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_pure_expr_fee5b14 *)((&F.h)->up))->l2), t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ha19atc(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_n1u7600(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_rammrit(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_fn_refs_tvld7g2(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_refs_tvld7g2 F;
    void * gm_l0; /* e */
    uint32_t gm_l2; /* f */
    uint32_t gm_l3; /* f */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    void * t6 = gm_l0;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)27ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint32_t t9 = GM_LD(uint32_t, ((((uint8_t *)t6) + 8) + 8));
            gm_l2 = t9;
            void * t10 = GM_LD(void *, ((uint8_t *)&F.l1));
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
            uint32_t t12 = gm_l2;
            if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srca29n3fkrpbdt, 204, 24);
            GM_ST(uint8_t, (((uint8_t *)t10) + (uintptr_t)t12 * 1), ((uint8_t)1));
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)28ULL));
            if (!t14) {
                goto gm_lb3;
            }
            uint32_t t15 = GM_LD(uint32_t, ((((uint8_t *)t6) + 8) + 8));
            gm_l3 = t15;
            void * t16 = GM_LD(void *, ((uint8_t *)&F.l1));
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
            uint32_t t18 = gm_l3;
            if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srca29n3fkrpbdt, 205, 26);
            GM_ST(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1), ((uint8_t)1));
            goto gm_lb1;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 203, 5);
    }
gm_lb1:;
    void * t19 = gm_l0;
    gm_closure t20 = ((gm_closure){(void *)gm_f_fn_8e5a7v7, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t19, t20);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_pure_l81kp3k(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_is_pure_l81kp3k F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    uint8_t gm_l2; /* m */
    void * gm_l3; /* def */
    uint8_t gm_l4; /* r */
    void * gm_l5; /* b */
    GM_STACK_CHECK(&F, 413u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    {
        {
            void * t9 = gm_l0;
            void * t10 = (void *)(((uint8_t *)t9) + 2656);
            uint32_t t11 = gm_l1;
            gm_tqs5p4n2tq19v t12 = gm_f_get_oe801t5(t10, t11);
            gm_l6 = t12;
            uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            uint8_t t14 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
            gm_l2 = t14;
            uint8_t t15 = gm_l2;
            uint8_t t16 = ((t15 == ((uint8_t)3ULL)));
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 2656);
    uint32_t t19 = gm_l1;
    gm_b0_1 t20 = gm_f_put_iucnhfg((void *)NULL, cx, NULL, t18, t19, ((uint8_t)1ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, ((uint8_t *)t21));
    uint32_t t23 = gm_l1;
    void * t24 = gm_f_func_27r26el((void *)NULL, cx, NULL, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t24;
    {
        void * t25 = gm_l3;
        gm_tq9qng821udh4 t26 = GM_LD(gm_tq9qng821udh4, (((uint8_t *)t25) + 96));
        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&t26) + 0));
        uint8_t t28 = (uint8_t)((t27 == ((uint8_t)0ULL)));
        gm_tq9qng821udh4 t29;
        memset(&t29, 0, sizeof t29);
        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)0ULL));
        if (t28) {
            gm_l9 = ((uint8_t)1);
        } else {
            void * t30 = gm_l3;
            gm_tq9qng821udh4 t31 = GM_LD(gm_tq9qng821udh4, (((uint8_t *)t30) + 96));
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&t31) + 0));
            uint8_t t33 = (uint8_t)((t32 == ((uint8_t)1ULL)));
            gm_tq9qng821udh4 t34;
            memset(&t34, 0, sizeof t34);
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)1ULL));
            gm_l9 = t33;
        }
    }
    uint8_t t35 = gm_l9;
    if (t35) {
        void * t36 = gm_l3;
        {
            {
                uint8_t t37 = (uint8_t)(((((uint8_t *)t36) + 88))[4] != 0);
                if (t37) {
                    goto gm_lb4;
                }
                gm_l10 = ((uint8_t)1);
                goto gm_lb3;
            }
gm_lb4:;
            {
                gm_l10 = ((uint8_t)0);
                goto gm_lb3;
            }
gm_lb5:;
            gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 144, 59);
        }
gm_lb3:;
        uint8_t t38 = gm_l10;
        gm_l8 = t38;
    } else {
        gm_l8 = ((uint8_t)0);
    }
    uint8_t t39 = gm_l8;
    if (t39) {
        void * t40 = gm_l3;
        uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t40) + 72) + 8));
        uint8_t t42 = ((t41 == ((uint64_t)0ULL)));
        gm_l7 = t42;
    } else {
        gm_l7 = ((uint8_t)0);
    }
    uint8_t t43 = gm_l7;
    gm_l4 = t43;
    uint8_t t44 = gm_l4;
    if (t44) {
        gm_l4 = ((uint8_t)0);
        {
            {
                void * t45 = gm_l3;
                uint8_t t46 = (uint8_t)(GM_LD(void *, (((uint8_t *)t45) + 152)) != 0);
                if (!t46) {
                    goto gm_lb7;
                }
                void * t47 = GM_LD(void *, (((uint8_t *)t45) + 152));
                gm_l5 = t47;
                void * t48 = gm_l0;
                void * t49 = gm_l5;
                uint8_t t50 = gm_f_pure_expr_fee5b14((void *)NULL, cx, NULL, t48, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t50;
                goto gm_lb6;
            }
gm_lb7:;
        }
gm_lb6:;
    }
    void * t51 = gm_l0;
    void * t52 = (void *)(((uint8_t *)t51) + 2656);
    uint32_t t53 = gm_l1;
    uint8_t t54 = gm_l4;
    if (t54) {
        gm_l11 = ((uint8_t)3ULL);
    } else {
        gm_l11 = ((uint8_t)2ULL);
    }
    uint8_t t55 = gm_l11;
    gm_b0_1 t56 = gm_f_put_iucnhfg((void *)NULL, cx, NULL, t52, t53, t55);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t57 = gm_l4;
    F.ret = t57;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_pure_l81kp3k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_is_pure_l81kp3k F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    uint8_t gm_l2; /* m */
    void * gm_l3; /* def */
    uint8_t gm_l4; /* r */
    void * gm_l5; /* b */
    GM_STACK_CHECK(&F, 413u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    {
        {
            void * t9 = gm_l0;
            void * t10 = (void *)(((uint8_t *)t9) + 2656);
            uint32_t t11 = gm_l1;
            gm_tqs5p4n2tq19v t12 = gm_f_get_oe801t5(t10, t11);
            gm_l6 = t12;
            uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            uint8_t t14 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
            gm_l2 = t14;
            uint8_t t15 = gm_l2;
            uint8_t t16 = ((t15 == ((uint8_t)3ULL)));
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 2656);
    uint32_t t19 = gm_l1;
    gm_b0_1 t20 = gm_f_put_iucnhfg_sso7d0d((void *)NULL, cx, NULL, t18, t19, ((uint8_t)1ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, ((uint8_t *)t21));
    uint32_t t23 = gm_l1;
    void * t24 = gm_f_func_27r26el_sso7d0d((void *)NULL, cx, NULL, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t24;
    {
        void * t25 = gm_l3;
        gm_tq9qng821udh4 t26 = GM_LD(gm_tq9qng821udh4, (((uint8_t *)t25) + 96));
        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&t26) + 0));
        uint8_t t28 = (uint8_t)((t27 == ((uint8_t)0ULL)));
        gm_tq9qng821udh4 t29;
        memset(&t29, 0, sizeof t29);
        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)0ULL));
        if (t28) {
            gm_l9 = ((uint8_t)1);
        } else {
            void * t30 = gm_l3;
            gm_tq9qng821udh4 t31 = GM_LD(gm_tq9qng821udh4, (((uint8_t *)t30) + 96));
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&t31) + 0));
            uint8_t t33 = (uint8_t)((t32 == ((uint8_t)1ULL)));
            gm_tq9qng821udh4 t34;
            memset(&t34, 0, sizeof t34);
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)1ULL));
            gm_l9 = t33;
        }
    }
    uint8_t t35 = gm_l9;
    if (t35) {
        void * t36 = gm_l3;
        {
            {
                uint8_t t37 = (uint8_t)(((((uint8_t *)t36) + 88))[4] != 0);
                if (t37) {
                    goto gm_lb4;
                }
                gm_l10 = ((uint8_t)1);
                goto gm_lb3;
            }
gm_lb4:;
            {
                gm_l10 = ((uint8_t)0);
                goto gm_lb3;
            }
gm_lb5:;
            gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 144, 59);
        }
gm_lb3:;
        uint8_t t38 = gm_l10;
        gm_l8 = t38;
    } else {
        gm_l8 = ((uint8_t)0);
    }
    uint8_t t39 = gm_l8;
    if (t39) {
        void * t40 = gm_l3;
        uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t40) + 72) + 8));
        uint8_t t42 = ((t41 == ((uint64_t)0ULL)));
        gm_l7 = t42;
    } else {
        gm_l7 = ((uint8_t)0);
    }
    uint8_t t43 = gm_l7;
    gm_l4 = t43;
    uint8_t t44 = gm_l4;
    if (t44) {
        gm_l4 = ((uint8_t)0);
        {
            {
                void * t45 = gm_l3;
                uint8_t t46 = (uint8_t)(GM_LD(void *, (((uint8_t *)t45) + 152)) != 0);
                if (!t46) {
                    goto gm_lb7;
                }
                void * t47 = GM_LD(void *, (((uint8_t *)t45) + 152));
                gm_l5 = t47;
                void * t48 = gm_l0;
                void * t49 = gm_l5;
                uint8_t t50 = gm_f_pure_expr_fee5b14_sso7d0d((void *)NULL, cx, NULL, t48, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t50;
                goto gm_lb6;
            }
gm_lb7:;
        }
gm_lb6:;
    }
    void * t51 = gm_l0;
    void * t52 = (void *)(((uint8_t *)t51) + 2656);
    uint32_t t53 = gm_l1;
    uint8_t t54 = gm_l4;
    if (t54) {
        gm_l11 = ((uint8_t)3ULL);
    } else {
        gm_l11 = ((uint8_t)2ULL);
    }
    uint8_t t55 = gm_l11;
    gm_b0_1 t56 = gm_f_put_iucnhfg_sso7d0d((void *)NULL, cx, NULL, t52, t53, t55);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t57 = gm_l4;
    F.ret = t57;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_mark_9cuka66(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mutated_locals_tltgkrt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_mutated_locals_tltgkrt F;
    void * gm_l1; /* e */
    gm_closure gm_l3; /* mark */
    void * gm_l4; /* p */
    gm_tao63pk3r18v5 gm_l5; /* sl */
    void * gm_l6; /* b */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_closure t8 = ((gm_closure){(void *)gm_f_mark_9cuka66, (void *)&F.h, cx});
    gm_l3 = t8;
    void * t9 = gm_l1;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)24ULL));
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = GM_LD(void *, ((((uint8_t *)t9) + 8) + 8));
            gm_l4 = t12;
            gm_closure t13 = gm_l3;
            void * t14 = gm_l4;
            gm_closure t15 = t13;
            gm_node *ccx16 = t15.cx;
            gm_node cn17; { gm_node *f = gm_find(cx, 587034433); if (f) { cn17 = *f; cn17.next = ccx16; ccx16 = &cn17; } }
            void * t18 = t15.code;
            gm_b0_1 t19;
            if (GM_PTR_TAGGED(t18)) {
                ((void (*)(void *))GM_PTR_UNTAG(t18))(t14);
            } else {
                t19 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t18)(t15.env, ccx16, NULL, t14);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)21ULL));
            if (!t21) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&gm_l5), ((((uint8_t *)t9) + 8) + 8), 32);
            gm_closure t22 = gm_l3;
            void * t23 = GM_LD(void *, ((uint8_t *)&gm_l5));
            gm_closure t24 = t22;
            gm_node *ccx25 = t24.cx;
            gm_node cn26; { gm_node *f = gm_find(cx, 587034433); if (f) { cn26 = *f; cn26.next = ccx25; ccx25 = &cn26; } }
            void * t27 = t24.code;
            gm_b0_1 t28;
            if (GM_PTR_TAGGED(t27)) {
                ((void (*)(void *))GM_PTR_UNTAG(t27))(t23);
            } else {
                t28 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t27)(t24.env, ccx25, NULL, t23);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)47ULL));
            if (!t30) {
                goto gm_lb4;
            }
            void * t31 = GM_LD(void *, ((((uint8_t *)t9) + 8) + 8));
            gm_l6 = t31;
            void * t32 = gm_l6;
            gm_closure t33 = gm_l3;
            gm_b0_1 t34 = gm_f_for_each_assign_place_k73nf5h((void *)NULL, cx, NULL, t32, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)49ULL));
            if (!t36) {
                goto gm_lb5;
            }
            memmove(((uint8_t *)&F.l7), ((((uint8_t *)t9) + 8) + 8), 40);
            void * t37 = GM_LD(void *, (((uint8_t *)&F.l7) + 24));
            gm_closure t38 = gm_l3;
            gm_b0_1 t39 = gm_f_for_each_assign_place_k73nf5h((void *)NULL, cx, NULL, t37, t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 191, 5);
    }
gm_lb1:;
    void * t40 = gm_l1;
    gm_closure t41 = ((gm_closure){(void *)gm_f_fn_rammrit, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t40, t41);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mutated_locals_tltgkrt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_mutated_locals_tltgkrt F;
    void * gm_l1; /* e */
    gm_closure gm_l3; /* mark */
    void * gm_l4; /* p */
    gm_tao63pk3r18v5 gm_l5; /* sl */
    void * gm_l6; /* b */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_closure t8 = ((gm_closure){(void *)gm_f_mark_9cuka66, (void *)&F.h, cx});
    gm_l3 = t8;
    void * t9 = gm_l1;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)24ULL));
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = GM_LD(void *, ((((uint8_t *)t9) + 8) + 8));
            gm_l4 = t12;
            gm_closure t13 = gm_l3;
            void * t14 = gm_l4;
            gm_closure t15 = t13;
            gm_node *ccx16 = t15.cx;
            gm_node cn17; { gm_node *f = gm_find(cx, 587034433); if (f) { cn17 = *f; cn17.next = ccx16; ccx16 = &cn17; } }
            void * t18 = t15.code;
            gm_b0_1 t19;
            if (GM_PTR_TAGGED(t18)) {
                ((void (*)(void *))GM_PTR_UNTAG(t18))(t14);
            } else {
                t19 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t18)(t15.env, ccx16, NULL, t14);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)21ULL));
            if (!t21) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&gm_l5), ((((uint8_t *)t9) + 8) + 8), 32);
            gm_closure t22 = gm_l3;
            void * t23 = GM_LD(void *, ((uint8_t *)&gm_l5));
            gm_closure t24 = t22;
            gm_node *ccx25 = t24.cx;
            gm_node cn26; { gm_node *f = gm_find(cx, 587034433); if (f) { cn26 = *f; cn26.next = ccx25; ccx25 = &cn26; } }
            void * t27 = t24.code;
            gm_b0_1 t28;
            if (GM_PTR_TAGGED(t27)) {
                ((void (*)(void *))GM_PTR_UNTAG(t27))(t23);
            } else {
                t28 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t27)(t24.env, ccx25, NULL, t23);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)47ULL));
            if (!t30) {
                goto gm_lb4;
            }
            void * t31 = GM_LD(void *, ((((uint8_t *)t9) + 8) + 8));
            gm_l6 = t31;
            void * t32 = gm_l6;
            gm_closure t33 = gm_l3;
            gm_b0_1 t34 = gm_f_for_each_assign_place_k73nf5h_sso7d0d((void *)NULL, cx, NULL, t32, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)49ULL));
            if (!t36) {
                goto gm_lb5;
            }
            memmove(((uint8_t *)&F.l7), ((((uint8_t *)t9) + 8) + 8), 40);
            void * t37 = GM_LD(void *, (((uint8_t *)&F.l7) + 24));
            gm_closure t38 = gm_l3;
            gm_b0_1 t39 = gm_f_for_each_assign_place_k73nf5h_sso7d0d((void *)NULL, cx, NULL, t37, t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 191, 5);
    }
gm_lb1:;
    void * t40 = gm_l1;
    gm_closure t41 = ((gm_closure){(void *)gm_f_fn_rammrit, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t40, t41);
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
__attribute__((aligned(4))) uint8_t gm_f_pure_expr_fee5b14(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_pure_expr_fee5b14 F;
    void * gm_l1; /* e */
    void * gm_l3; /* b */
    uint32_t gm_l6; /* h */
    gm_t15hmfia7l7vj gm_l7; /* op */
    GM_STACK_CHECK(&F, 242u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = ((uint8_t)1);
    void * t44 = gm_l1;
    {
        {
            uint8_t t45 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)47ULL));
            if (!t46) {
                goto gm_lb2;
            }
            void * t47 = GM_LD(void *, ((((uint8_t *)t44) + 8) + 8));
            gm_l3 = t47;
            void * t48 = gm_l3;
            gm_closure t49 = ((gm_closure){(void *)gm_f_fn_d7ocfqb, (void *)&F.h, cx});
            gm_f_for_each_assign_place_2h4hq4r(t48, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)49ULL));
            if (!t51) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l4), ((((uint8_t *)t44) + 8) + 8), 40);
            void * t52 = GM_LD(void *, (((uint8_t *)&F.l4) + 24));
            gm_closure t53 = ((gm_closure){(void *)gm_f_fn_bf6th1o, (void *)&F.h, cx});
            gm_f_for_each_assign_place_2h4hq4r(t52, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)35ULL));
            if (!t55) {
                goto gm_lb4;
            }
            memmove(((uint8_t *)&F.l5), ((((uint8_t *)t44) + 8) + 8), 40);
            {
                {
                    uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                    uint8_t t57 = (uint8_t)(t56 == ((uint8_t)0ULL));
                    if (!t57) {
                        goto gm_lb6;
                    }
                    uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 8));
                    gm_l6 = t58;
                    void * t59 = F.l0;
                    uint32_t t60 = gm_l6;
                    uint8_t t61 = gm_f_is_pure_l81kp3k((void *)NULL, cx, NULL, t59, t60);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l2 = t61;
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    F.l2 = ((uint8_t)0);
                    goto gm_lb5;
                }
gm_lb7:;
                gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 169, 29);
            }
gm_lb5:;
            goto gm_lb1;
        }
gm_lb4:;
        {
            {
                {
                    uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t63 = (uint8_t)(t62 == ((uint8_t)60ULL));
                    if (!t63) {
                        goto gm_lb10;
                    }
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t65 = (uint8_t)(t64 == ((uint8_t)28ULL));
                    if (!t65) {
                        goto gm_lb11;
                    }
                    goto gm_lb9;
                }
gm_lb11:;
                {
                    uint8_t t66 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t67 = (uint8_t)(t66 == ((uint8_t)29ULL));
                    if (!t67) {
                        goto gm_lb12;
                    }
                    goto gm_lb9;
                }
gm_lb12:;
                {
                    uint8_t t68 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)54ULL));
                    if (!t69) {
                        goto gm_lb13;
                    }
                    goto gm_lb9;
                }
gm_lb13:;
                {
                    uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t71 = (uint8_t)(t70 == ((uint8_t)55ULL));
                    if (!t71) {
                        goto gm_lb14;
                    }
                    goto gm_lb9;
                }
gm_lb14:;
                {
                    uint8_t t72 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)56ULL));
                    if (!t73) {
                        goto gm_lb15;
                    }
                    goto gm_lb9;
                }
gm_lb15:;
                {
                    uint8_t t74 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t75 = (uint8_t)(t74 == ((uint8_t)57ULL));
                    if (!t75) {
                        goto gm_lb16;
                    }
                    goto gm_lb9;
                }
gm_lb16:;
                {
                    uint8_t t76 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t77 = (uint8_t)(t76 == ((uint8_t)59ULL));
                    if (!t77) {
                        goto gm_lb17;
                    }
                    goto gm_lb9;
                }
gm_lb17:;
                {
                    uint8_t t78 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t79 = (uint8_t)(t78 == ((uint8_t)17ULL));
                    if (!t79) {
                        goto gm_lb18;
                    }
                    goto gm_lb9;
                }
gm_lb18:;
                {
                    uint8_t t80 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t81 = (uint8_t)(t80 == ((uint8_t)16ULL));
                    if (!t81) {
                        goto gm_lb19;
                    }
                    goto gm_lb9;
                }
gm_lb19:;
                goto gm_lb8;
            }
gm_lb9:;
            F.l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t82 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
            uint8_t t83 = (uint8_t)(t82 == ((uint8_t)34ULL));
            if (!t83) {
                goto gm_lb20;
            }
            gm_t15hmfia7l7vj t84 = GM_LD(gm_t15hmfia7l7vj, ((((uint8_t *)t44) + 8) + 8));
            gm_l7 = t84;
            {
                {
                    {
                        {
                            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t86 = (uint8_t)(t85 == ((uint8_t)69ULL));
                            if (!t86) {
                                goto gm_lb24;
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t88 = (uint8_t)(t87 == ((uint8_t)70ULL));
                            if (!t88) {
                                goto gm_lb25;
                            }
                            goto gm_lb23;
                        }
gm_lb25:;
                        {
                            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)71ULL));
                            if (!t90) {
                                goto gm_lb26;
                            }
                            goto gm_lb23;
                        }
gm_lb26:;
                        {
                            uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t92 = (uint8_t)(t91 == ((uint8_t)72ULL));
                            if (!t92) {
                                goto gm_lb27;
                            }
                            goto gm_lb23;
                        }
gm_lb27:;
                        {
                            uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t94 = (uint8_t)(t93 == ((uint8_t)75ULL));
                            if (!t94) {
                                goto gm_lb28;
                            }
                            goto gm_lb23;
                        }
gm_lb28:;
                        {
                            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)76ULL));
                            if (!t96) {
                                goto gm_lb29;
                            }
                            goto gm_lb23;
                        }
gm_lb29:;
                        {
                            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t98 = (uint8_t)(t97 == ((uint8_t)77ULL));
                            if (!t98) {
                                goto gm_lb30;
                            }
                            goto gm_lb23;
                        }
gm_lb30:;
                        {
                            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t100 = (uint8_t)(t99 == ((uint8_t)78ULL));
                            if (!t100) {
                                goto gm_lb31;
                            }
                            goto gm_lb23;
                        }
gm_lb31:;
                        {
                            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)79ULL));
                            if (!t102) {
                                goto gm_lb32;
                            }
                            goto gm_lb23;
                        }
gm_lb32:;
                        {
                            uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t104 = (uint8_t)(t103 == ((uint8_t)80ULL));
                            if (!t104) {
                                goto gm_lb33;
                            }
                            goto gm_lb23;
                        }
gm_lb33:;
                        {
                            uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t106 = (uint8_t)(t105 == ((uint8_t)81ULL));
                            if (!t106) {
                                goto gm_lb34;
                            }
                            goto gm_lb23;
                        }
gm_lb34:;
                        {
                            uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t108 = (uint8_t)(t107 == ((uint8_t)82ULL));
                            if (!t108) {
                                goto gm_lb35;
                            }
                            goto gm_lb23;
                        }
gm_lb35:;
                        {
                            uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)83ULL));
                            if (!t110) {
                                goto gm_lb36;
                            }
                            goto gm_lb23;
                        }
gm_lb36:;
                        {
                            uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t112 = (uint8_t)(t111 == ((uint8_t)84ULL));
                            if (!t112) {
                                goto gm_lb37;
                            }
                            goto gm_lb23;
                        }
gm_lb37:;
                        {
                            uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t114 = (uint8_t)(t113 == ((uint8_t)85ULL));
                            if (!t114) {
                                goto gm_lb38;
                            }
                            goto gm_lb23;
                        }
gm_lb38:;
                        {
                            uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t116 = (uint8_t)(t115 == ((uint8_t)86ULL));
                            if (!t116) {
                                goto gm_lb39;
                            }
                            goto gm_lb23;
                        }
gm_lb39:;
                        {
                            uint8_t t117 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t118 = (uint8_t)(t117 == ((uint8_t)87ULL));
                            if (!t118) {
                                goto gm_lb40;
                            }
                            goto gm_lb23;
                        }
gm_lb40:;
                        goto gm_lb22;
                    }
gm_lb23:;
                    F.l2 = ((uint8_t)0);
                    goto gm_lb21;
                }
gm_lb22:;
                {
                    goto gm_lb21;
                }
gm_lb41:;
                gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 174, 28);
            }
gm_lb21:;
            goto gm_lb1;
        }
gm_lb20:;
        {
            goto gm_lb1;
        }
gm_lb42:;
        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 166, 5);
    }
gm_lb1:;
    uint8_t t119 = F.l2;
    uint8_t t120 = (uint8_t)!t119;
    if (t120) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t121 = gm_l1;
    gm_closure t122 = ((gm_closure){(void *)gm_f_fn_ha19atc, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t121, t122);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t123 = F.l2;
    F.ret = t123;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_pure_expr_fee5b14_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_pure_expr_fee5b14 F;
    void * gm_l1; /* e */
    void * gm_l3; /* b */
    uint32_t gm_l6; /* h */
    gm_t15hmfia7l7vj gm_l7; /* op */
    GM_STACK_CHECK(&F, 242u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = ((uint8_t)1);
    void * t44 = gm_l1;
    {
        {
            uint8_t t45 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)47ULL));
            if (!t46) {
                goto gm_lb2;
            }
            void * t47 = GM_LD(void *, ((((uint8_t *)t44) + 8) + 8));
            gm_l3 = t47;
            void * t48 = gm_l3;
            gm_closure t49 = ((gm_closure){(void *)gm_f_fn_d7ocfqb, (void *)&F.h, cx});
            gm_f_for_each_assign_place_2h4hq4r(t48, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)49ULL));
            if (!t51) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l4), ((((uint8_t *)t44) + 8) + 8), 40);
            void * t52 = GM_LD(void *, (((uint8_t *)&F.l4) + 24));
            gm_closure t53 = ((gm_closure){(void *)gm_f_fn_bf6th1o, (void *)&F.h, cx});
            gm_f_for_each_assign_place_2h4hq4r(t52, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)35ULL));
            if (!t55) {
                goto gm_lb4;
            }
            memmove(((uint8_t *)&F.l5), ((((uint8_t *)t44) + 8) + 8), 40);
            {
                {
                    uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                    uint8_t t57 = (uint8_t)(t56 == ((uint8_t)0ULL));
                    if (!t57) {
                        goto gm_lb6;
                    }
                    uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 8));
                    gm_l6 = t58;
                    void * t59 = F.l0;
                    uint32_t t60 = gm_l6;
                    uint8_t t61 = gm_f_is_pure_l81kp3k_sso7d0d((void *)NULL, cx, NULL, t59, t60);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l2 = t61;
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    F.l2 = ((uint8_t)0);
                    goto gm_lb5;
                }
gm_lb7:;
                gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 169, 29);
            }
gm_lb5:;
            goto gm_lb1;
        }
gm_lb4:;
        {
            {
                {
                    uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t63 = (uint8_t)(t62 == ((uint8_t)60ULL));
                    if (!t63) {
                        goto gm_lb10;
                    }
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t65 = (uint8_t)(t64 == ((uint8_t)28ULL));
                    if (!t65) {
                        goto gm_lb11;
                    }
                    goto gm_lb9;
                }
gm_lb11:;
                {
                    uint8_t t66 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t67 = (uint8_t)(t66 == ((uint8_t)29ULL));
                    if (!t67) {
                        goto gm_lb12;
                    }
                    goto gm_lb9;
                }
gm_lb12:;
                {
                    uint8_t t68 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)54ULL));
                    if (!t69) {
                        goto gm_lb13;
                    }
                    goto gm_lb9;
                }
gm_lb13:;
                {
                    uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t71 = (uint8_t)(t70 == ((uint8_t)55ULL));
                    if (!t71) {
                        goto gm_lb14;
                    }
                    goto gm_lb9;
                }
gm_lb14:;
                {
                    uint8_t t72 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)56ULL));
                    if (!t73) {
                        goto gm_lb15;
                    }
                    goto gm_lb9;
                }
gm_lb15:;
                {
                    uint8_t t74 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t75 = (uint8_t)(t74 == ((uint8_t)57ULL));
                    if (!t75) {
                        goto gm_lb16;
                    }
                    goto gm_lb9;
                }
gm_lb16:;
                {
                    uint8_t t76 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t77 = (uint8_t)(t76 == ((uint8_t)59ULL));
                    if (!t77) {
                        goto gm_lb17;
                    }
                    goto gm_lb9;
                }
gm_lb17:;
                {
                    uint8_t t78 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t79 = (uint8_t)(t78 == ((uint8_t)17ULL));
                    if (!t79) {
                        goto gm_lb18;
                    }
                    goto gm_lb9;
                }
gm_lb18:;
                {
                    uint8_t t80 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                    uint8_t t81 = (uint8_t)(t80 == ((uint8_t)16ULL));
                    if (!t81) {
                        goto gm_lb19;
                    }
                    goto gm_lb9;
                }
gm_lb19:;
                goto gm_lb8;
            }
gm_lb9:;
            F.l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t82 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
            uint8_t t83 = (uint8_t)(t82 == ((uint8_t)34ULL));
            if (!t83) {
                goto gm_lb20;
            }
            gm_t15hmfia7l7vj t84 = GM_LD(gm_t15hmfia7l7vj, ((((uint8_t *)t44) + 8) + 8));
            gm_l7 = t84;
            {
                {
                    {
                        {
                            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t86 = (uint8_t)(t85 == ((uint8_t)69ULL));
                            if (!t86) {
                                goto gm_lb24;
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t88 = (uint8_t)(t87 == ((uint8_t)70ULL));
                            if (!t88) {
                                goto gm_lb25;
                            }
                            goto gm_lb23;
                        }
gm_lb25:;
                        {
                            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)71ULL));
                            if (!t90) {
                                goto gm_lb26;
                            }
                            goto gm_lb23;
                        }
gm_lb26:;
                        {
                            uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t92 = (uint8_t)(t91 == ((uint8_t)72ULL));
                            if (!t92) {
                                goto gm_lb27;
                            }
                            goto gm_lb23;
                        }
gm_lb27:;
                        {
                            uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t94 = (uint8_t)(t93 == ((uint8_t)75ULL));
                            if (!t94) {
                                goto gm_lb28;
                            }
                            goto gm_lb23;
                        }
gm_lb28:;
                        {
                            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)76ULL));
                            if (!t96) {
                                goto gm_lb29;
                            }
                            goto gm_lb23;
                        }
gm_lb29:;
                        {
                            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t98 = (uint8_t)(t97 == ((uint8_t)77ULL));
                            if (!t98) {
                                goto gm_lb30;
                            }
                            goto gm_lb23;
                        }
gm_lb30:;
                        {
                            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t100 = (uint8_t)(t99 == ((uint8_t)78ULL));
                            if (!t100) {
                                goto gm_lb31;
                            }
                            goto gm_lb23;
                        }
gm_lb31:;
                        {
                            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)79ULL));
                            if (!t102) {
                                goto gm_lb32;
                            }
                            goto gm_lb23;
                        }
gm_lb32:;
                        {
                            uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t104 = (uint8_t)(t103 == ((uint8_t)80ULL));
                            if (!t104) {
                                goto gm_lb33;
                            }
                            goto gm_lb23;
                        }
gm_lb33:;
                        {
                            uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t106 = (uint8_t)(t105 == ((uint8_t)81ULL));
                            if (!t106) {
                                goto gm_lb34;
                            }
                            goto gm_lb23;
                        }
gm_lb34:;
                        {
                            uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t108 = (uint8_t)(t107 == ((uint8_t)82ULL));
                            if (!t108) {
                                goto gm_lb35;
                            }
                            goto gm_lb23;
                        }
gm_lb35:;
                        {
                            uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)83ULL));
                            if (!t110) {
                                goto gm_lb36;
                            }
                            goto gm_lb23;
                        }
gm_lb36:;
                        {
                            uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t112 = (uint8_t)(t111 == ((uint8_t)84ULL));
                            if (!t112) {
                                goto gm_lb37;
                            }
                            goto gm_lb23;
                        }
gm_lb37:;
                        {
                            uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t114 = (uint8_t)(t113 == ((uint8_t)85ULL));
                            if (!t114) {
                                goto gm_lb38;
                            }
                            goto gm_lb23;
                        }
gm_lb38:;
                        {
                            uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t116 = (uint8_t)(t115 == ((uint8_t)86ULL));
                            if (!t116) {
                                goto gm_lb39;
                            }
                            goto gm_lb23;
                        }
gm_lb39:;
                        {
                            uint8_t t117 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                            uint8_t t118 = (uint8_t)(t117 == ((uint8_t)87ULL));
                            if (!t118) {
                                goto gm_lb40;
                            }
                            goto gm_lb23;
                        }
gm_lb40:;
                        goto gm_lb22;
                    }
gm_lb23:;
                    F.l2 = ((uint8_t)0);
                    goto gm_lb21;
                }
gm_lb22:;
                {
                    goto gm_lb21;
                }
gm_lb41:;
                gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 174, 28);
            }
gm_lb21:;
            goto gm_lb1;
        }
gm_lb20:;
        {
            goto gm_lb1;
        }
gm_lb42:;
        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 166, 5);
    }
gm_lb1:;
    uint8_t t119 = F.l2;
    uint8_t t120 = (uint8_t)!t119;
    if (t120) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t121 = gm_l1;
    gm_closure t122 = ((gm_closure){(void *)gm_f_fn_ha19atc, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t121, t122);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t123 = F.l2;
    F.ret = t123;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_steady_arg_7904qej(void * a0, uint32_t a1, void * a2, gm_b16_8 a3, void * a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_steady_arg_7904qej F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* caller */
    void * gm_l2; /* a */
    gm_b16_8 gm_l3; /* written */
    void * gm_l4; /* captured */
    uint32_t gm_l5; /* l */
    GM_STACK_CHECK(&F, 186u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l6;
    gm_t9805qtonbsag gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_tqs5p4n2tq19v gm_l10;
    void * t18 = gm_l2;
    {
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)36ULL));
            if (!t20) {
                goto gm_lb2;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)37ULL));
            if (!t22) {
                goto gm_lb3;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)35ULL));
            if (!t24) {
                goto gm_lb4;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)0ULL));
            if (!t26) {
                goto gm_lb5;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)3ULL));
            if (!t28) {
                goto gm_lb6;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)1ULL));
            if (!t30) {
                goto gm_lb7;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)4ULL));
            if (!t32) {
                goto gm_lb8;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)5ULL));
            if (!t34) {
                goto gm_lb9;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t18) + 8) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)14ULL));
            if (!t36) {
                goto gm_lb10;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb10:;
        {
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 128, 8);
    }
gm_lb1:;
    uint8_t t37 = gm_l6;
    if (t37) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    {
        {
            void * t38 = gm_l0;
            void * t39 = GM_LD(void *, ((uint8_t *)t38));
            void * t40 = GM_LD(void *, ((uint8_t *)t39));
            void * t41 = gm_l2;
            gm_t9805qtonbsag t42 = gm_f_root_local_40frg7f(t40, t41);
            gm_l7 = t42;
            uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l7))[4] != 0);
            if (!t43) {
                goto gm_lb13;
            }
            uint32_t t44 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
            gm_l5 = t44;
            uint32_t t45 = gm_l5;
            gm_b16_8 t46 = gm_l3;
            uint8_t t47 = 0;
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t46) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t46))) + i * 4, ((uint8_t *)&t45))) { t47 = 1; break; }
            uint8_t t48 = (uint8_t)(!t47);
            if (t48) {
                void * t49 = gm_l4;
                uint32_t t50 = gm_l1;
                uint32_t t51 = gm_l5;
                gm_tcc1rq4n1avb2 t52;
                GM_ST(uint32_t, ((uint8_t *)&t52 + 0), t50);
                GM_ST(uint32_t, ((uint8_t *)&t52 + 4), t51);
                gm_tqs5p4n2tq19v t53 = gm_f_get_ag7vhtq(t49, t52);
                gm_l10 = t53;
                {
                    {
                        uint8_t t54 = (uint8_t)((((uint8_t *)&gm_l10))[1] != 0);
                        if (t54) {
                            goto gm_lb15;
                        }
                        gm_l9 = ((uint8_t)1);
                        goto gm_lb14;
                    }
gm_lb15:;
                    {
                        gm_l9 = ((uint8_t)0);
                        goto gm_lb14;
                    }
gm_lb16:;
                    gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 132, 66);
                }
gm_lb14:;
                uint8_t t55 = gm_l9;
                gm_l8 = t55;
            } else {
                gm_l8 = ((uint8_t)0);
            }
            uint8_t t56 = gm_l8;
            F.ret = t56;
            goto gm_fret;
        }
gm_lb13:;
    }
gm_lb12:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_steady_params_ng2sd7r(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_steady_params_ng2sd7r F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* x */
    GM_STACK_CHECK(&F, 352u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    void * t10 = gm_l0;
    {
        {
            uint8_t t11 = (uint8_t)(((((uint8_t *)t10) + 2720))[40] != 0);
            if (t11) {
                goto gm_lb2;
            }
            gm_l8 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l8 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 54, 8);
    }
gm_lb1:;
    uint8_t t12 = gm_l8;
    if (t12) {
        {
            void * t13 = gm_l0;
            gm_f_compute_steady_c2v2ffl((void *)&F.l2, (void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t14 = gm_l0;
            gm_trqfvmjtt4sij t15 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
            gm_tqetrgo0q24b5 t16;
            GM_ST(uint8_t, (uint8_t *)&t16 + 41, 0);
            GM_ST(uint16_t, (uint8_t *)&t16 + 42, 0);
            GM_ST(uint32_t, (uint8_t *)&t16 + 44, 0);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t16), t15);
            ((uint8_t *)&t16)[40] = 1;
            GM_ST(gm_tqetrgo0q24b5, (((uint8_t *)t14) + 2720), t16);
        }
    }
    {
        void * t17 = gm_l0;
        uint8_t t18 = (uint8_t)(((((uint8_t *)t17) + 2720))[40] != 0);
        if (!t18) gm_trap("unwrap of null", gm_srca29n3fkrpbdt, 58, 12);
        memmove(((uint8_t *)&F.l3), (((uint8_t *)t17) + 2720), 40);
    }
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_s83jn2q((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t19;
    }
    void * t20 = GM_LD(void *, ((uint8_t *)&F.l3));
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    uint32_t t22 = gm_l1;
    if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srca29n3fkrpbdt, 61, 14);
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t20) + (uintptr_t)t22 * 16));
    gm_l5 = t23;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t24 = gm_l6;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb4;
            }
            {
                void * t27 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t29 = gm_l6;
                {
                    {
                        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t27) + (uintptr_t)t29 * 1));
                        gm_l7 = t30;
                        void * t31 = (void *)((uint8_t *)&F.l4);
                        uint8_t t32 = gm_l7;
                        gm_b0_1 t33 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t31, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 61, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t34 = gm_l6;
            uint64_t t35 = (uint64_t)((uint64_t)t34 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t35;
        }
    }
gm_lb4:;
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_steady_params_ng2sd7r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_steady_params_ng2sd7r F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* x */
    GM_STACK_CHECK(&F, 352u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    void * t10 = gm_l0;
    {
        {
            uint8_t t11 = (uint8_t)(((((uint8_t *)t10) + 2720))[40] != 0);
            if (t11) {
                goto gm_lb2;
            }
            gm_l8 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l8 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 54, 8);
    }
gm_lb1:;
    uint8_t t12 = gm_l8;
    if (t12) {
        {
            void * t13 = gm_l0;
            gm_f_compute_steady_c2v2ffl_sso7d0d((void *)&F.l2, (void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t14 = gm_l0;
            gm_trqfvmjtt4sij t15 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
            gm_tqetrgo0q24b5 t16;
            GM_ST(uint8_t, (uint8_t *)&t16 + 41, 0);
            GM_ST(uint16_t, (uint8_t *)&t16 + 42, 0);
            GM_ST(uint32_t, (uint8_t *)&t16 + 44, 0);
            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t16), t15);
            ((uint8_t *)&t16)[40] = 1;
            GM_ST(gm_tqetrgo0q24b5, (((uint8_t *)t14) + 2720), t16);
        }
    }
    {
        void * t17 = gm_l0;
        uint8_t t18 = (uint8_t)(((((uint8_t *)t17) + 2720))[40] != 0);
        if (!t18) gm_trap("unwrap of null", gm_srca29n3fkrpbdt, 58, 12);
        memmove(((uint8_t *)&F.l3), (((uint8_t *)t17) + 2720), 40);
    }
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_s83jn2q_sso7d0d((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t19;
    }
    void * t20 = GM_LD(void *, ((uint8_t *)&F.l3));
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    uint32_t t22 = gm_l1;
    if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srca29n3fkrpbdt, 61, 14);
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t20) + (uintptr_t)t22 * 16));
    gm_l5 = t23;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t24 = gm_l6;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb4;
            }
            {
                void * t27 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t29 = gm_l6;
                {
                    {
                        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t27) + (uintptr_t)t29 * 1));
                        gm_l7 = t30;
                        void * t31 = (void *)((uint8_t *)&F.l4);
                        uint8_t t32 = gm_l7;
                        gm_b0_1 t33 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t31, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 61, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t34 = gm_l6;
            uint64_t t35 = (uint64_t)((uint64_t)t34 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t35;
        }
    }
gm_lb4:;
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_value_fn_refs_jv5jhbq(void *env, gm_node *cx, gm_node *inst, const void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_value_fn_refs_jv5jhbq F;
    gm_b16_8 gm_l1; /* out */
    void * gm_l2; /* seen */
    uint32_t gm_l3; /* f */
    void * gm_l4; /* a */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_tkaapcii86udk gm_l8; /* pl */
    gm_tkaapcii86udk gm_l9; /* start */
    void * gm_l10; /* x */
    void * gm_l11; /* x */
    void * gm_l12; /* x */
    void * gm_l13; /* payload */
    void * gm_l14; /* x */
    GM_STACK_CHECK(&F, 470u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    gm_l2 = a2;
    {
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)11ULL));
            if (!t22) {
                goto gm_lb2;
            }
            uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)&F.l0) + 16));
            gm_l3 = t23;
            void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint32_t t26 = gm_l3;
            if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srca29n3fkrpbdt, 215, 21);
            GM_ST(uint8_t, (((uint8_t *)t24) + (uintptr_t)t26 * 1), ((uint8_t)1));
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)3ULL));
            if (!t28) {
                goto gm_lb3;
            }
            void * t29 = GM_LD(void *, (((uint8_t *)&F.l0) + 16));
            gm_l4 = t29;
            void * t30 = gm_l4;
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)t30));
            gm_l5 = t31;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t32 = gm_l6;
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t34 = (t32 < t33);
                    if (!t34) {
                        goto gm_lb4;
                    }
                    {
                        void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t37 = gm_l6;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l7), (((uint8_t *)t35) + (uintptr_t)t37 * 48), 48);
                                }
                                {
                                    gm_b16_8 t38 = gm_l1;
                                    void * t39 = gm_l2;
                                    gm_b0_1 t40 = gm_f_value_fn_refs_jv5jhbq((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)&F.l7)), t38, t39);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 216, 20);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t41 = gm_l6;
                    uint64_t t42 = (uint64_t)((uint64_t)t41 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t42;
                }
            }
gm_lb4:;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)4ULL));
            if (!t44) {
                goto gm_lb9;
            }
            memmove(((uint8_t *)&gm_l8), (((uint8_t *)&F.l0) + 16), 24);
            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l8));
            gm_b16_8 t46 = gm_l1;
            void * t47 = gm_l2;
            gm_b0_1 t48 = gm_f_cell_fn_refs_6icb85l((void *)NULL, cx, NULL, t45, t46, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t50 = (uint8_t)(t49 == ((uint8_t)5ULL));
            if (!t50) {
                goto gm_lb10;
            }
            memmove(((uint8_t *)&gm_l9), (((uint8_t *)&F.l0) + 16), 24);
            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l9));
            gm_b16_8 t52 = gm_l1;
            void * t53 = gm_l2;
            gm_b0_1 t54 = gm_f_cell_fn_refs_6icb85l((void *)NULL, cx, NULL, t51, t52, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            {
                {
                    uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
                    uint8_t t56 = (uint8_t)(t55 == ((uint8_t)7ULL));
                    if (!t56) {
                        goto gm_lb13;
                    }
                    void * t57 = GM_LD(void *, (((uint8_t *)&F.l0) + 16));
                    gm_l10 = t57;
                    goto gm_lb12;
                }
gm_lb13:;
                {
                    uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
                    uint8_t t59 = (uint8_t)(t58 == ((uint8_t)8ULL));
                    if (!t59) {
                        goto gm_lb14;
                    }
                    void * t60 = GM_LD(void *, (((uint8_t *)&F.l0) + 16));
                    gm_l10 = t60;
                    goto gm_lb12;
                }
gm_lb14:;
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)9ULL));
                    if (!t62) {
                        goto gm_lb15;
                    }
                    void * t63 = GM_LD(void *, (((uint8_t *)&F.l0) + 16));
                    gm_l10 = t63;
                    goto gm_lb12;
                }
gm_lb15:;
                goto gm_lb11;
            }
gm_lb12:;
            void * t64 = gm_l10;
            gm_b16_8 t65 = gm_l1;
            void * t66 = gm_l2;
            gm_b0_1 t67 = gm_f_value_fn_refs_jv5jhbq((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)t64)), t65, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t69 = (uint8_t)(t68 == ((uint8_t)10ULL));
            if (!t69) {
                goto gm_lb16;
            }
            void * t70 = GM_LD(void *, ((((uint8_t *)&F.l0) + 16) + 8));
            gm_l13 = t70;
            {
                {
                    uint8_t t71 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l13)) != 0);
                    if (!t71) {
                        goto gm_lb18;
                    }
                    void * t72 = GM_LD(void *, ((uint8_t *)&gm_l13));
                    gm_l14 = t72;
                    void * t73 = gm_l14;
                    gm_b16_8 t74 = gm_l1;
                    void * t75 = gm_l2;
                    gm_b0_1 t76 = gm_f_value_fn_refs_jv5jhbq((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)t73)), t74, t75);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb17;
                }
gm_lb18:;
            }
gm_lb17:;
            goto gm_lb1;
        }
gm_lb16:;
        {
            goto gm_lb1;
        }
gm_lb19:;
        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 214, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_value_fn_refs_jv5jhbq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_value_fn_refs_jv5jhbq F;
    gm_b16_8 gm_l1; /* out */
    void * gm_l2; /* seen */
    uint32_t gm_l3; /* f */
    void * gm_l4; /* a */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_tkaapcii86udk gm_l8; /* pl */
    gm_tkaapcii86udk gm_l9; /* start */
    void * gm_l10; /* x */
    void * gm_l11; /* x */
    void * gm_l12; /* x */
    void * gm_l13; /* payload */
    void * gm_l14; /* x */
    GM_STACK_CHECK(&F, 470u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    gm_l2 = a2;
    {
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)11ULL));
            if (!t22) {
                goto gm_lb2;
            }
            uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)&F.l0) + 16));
            gm_l3 = t23;
            void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint32_t t26 = gm_l3;
            if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srca29n3fkrpbdt, 215, 21);
            GM_ST(uint8_t, (((uint8_t *)t24) + (uintptr_t)t26 * 1), ((uint8_t)1));
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)3ULL));
            if (!t28) {
                goto gm_lb3;
            }
            void * t29 = GM_LD(void *, (((uint8_t *)&F.l0) + 16));
            gm_l4 = t29;
            void * t30 = gm_l4;
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)t30));
            gm_l5 = t31;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t32 = gm_l6;
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t34 = (t32 < t33);
                    if (!t34) {
                        goto gm_lb4;
                    }
                    {
                        void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t37 = gm_l6;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l7), (((uint8_t *)t35) + (uintptr_t)t37 * 48), 48);
                                }
                                {
                                    gm_b16_8 t38 = gm_l1;
                                    void * t39 = gm_l2;
                                    gm_b0_1 t40 = gm_f_value_fn_refs_jv5jhbq_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)&F.l7)), t38, t39);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 216, 20);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t41 = gm_l6;
                    uint64_t t42 = (uint64_t)((uint64_t)t41 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t42;
                }
            }
gm_lb4:;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)4ULL));
            if (!t44) {
                goto gm_lb9;
            }
            memmove(((uint8_t *)&gm_l8), (((uint8_t *)&F.l0) + 16), 24);
            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l8));
            gm_b16_8 t46 = gm_l1;
            void * t47 = gm_l2;
            gm_b0_1 t48 = gm_f_cell_fn_refs_6icb85l_sso7d0d((void *)NULL, cx, NULL, t45, t46, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t50 = (uint8_t)(t49 == ((uint8_t)5ULL));
            if (!t50) {
                goto gm_lb10;
            }
            memmove(((uint8_t *)&gm_l9), (((uint8_t *)&F.l0) + 16), 24);
            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l9));
            gm_b16_8 t52 = gm_l1;
            void * t53 = gm_l2;
            gm_b0_1 t54 = gm_f_cell_fn_refs_6icb85l_sso7d0d((void *)NULL, cx, NULL, t51, t52, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            {
                {
                    uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
                    uint8_t t56 = (uint8_t)(t55 == ((uint8_t)7ULL));
                    if (!t56) {
                        goto gm_lb13;
                    }
                    void * t57 = GM_LD(void *, (((uint8_t *)&F.l0) + 16));
                    gm_l10 = t57;
                    goto gm_lb12;
                }
gm_lb13:;
                {
                    uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
                    uint8_t t59 = (uint8_t)(t58 == ((uint8_t)8ULL));
                    if (!t59) {
                        goto gm_lb14;
                    }
                    void * t60 = GM_LD(void *, (((uint8_t *)&F.l0) + 16));
                    gm_l10 = t60;
                    goto gm_lb12;
                }
gm_lb14:;
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)9ULL));
                    if (!t62) {
                        goto gm_lb15;
                    }
                    void * t63 = GM_LD(void *, (((uint8_t *)&F.l0) + 16));
                    gm_l10 = t63;
                    goto gm_lb12;
                }
gm_lb15:;
                goto gm_lb11;
            }
gm_lb12:;
            void * t64 = gm_l10;
            gm_b16_8 t65 = gm_l1;
            void * t66 = gm_l2;
            gm_b0_1 t67 = gm_f_value_fn_refs_jv5jhbq_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)t64)), t65, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t69 = (uint8_t)(t68 == ((uint8_t)10ULL));
            if (!t69) {
                goto gm_lb16;
            }
            void * t70 = GM_LD(void *, ((((uint8_t *)&F.l0) + 16) + 8));
            gm_l13 = t70;
            {
                {
                    uint8_t t71 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l13)) != 0);
                    if (!t71) {
                        goto gm_lb18;
                    }
                    void * t72 = GM_LD(void *, ((uint8_t *)&gm_l13));
                    gm_l14 = t72;
                    void * t73 = gm_l14;
                    gm_b16_8 t74 = gm_l1;
                    void * t75 = gm_l2;
                    gm_b0_1 t76 = gm_f_value_fn_refs_jv5jhbq_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)t73)), t74, t75);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb17;
                }
gm_lb18:;
            }
gm_lb17:;
            goto gm_lb1;
        }
gm_lb16:;
        {
            goto gm_lb1;
        }
gm_lb19:;
        gm_trap("no match arm matched the scrutinee", gm_srca29n3fkrpbdt, 214, 5);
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
