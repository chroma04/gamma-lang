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
typedef struct gm_cs3cuou245tr5f { _Bool f0; _Bool f1; _Bool f2; } gm_cs3cuou245tr5f;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1c23houpq5_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k26087qrbis_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4r4naur081_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k5e1r4pi5oj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k5mdrompu9b_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_khrsvrpqlfg_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klmin0lakrd_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
_Static_assert(sizeof(gm_cs3cuou245tr5f) == 3 && _Alignof(gm_cs3cuou245tr5f) == 1 && offsetof(gm_cs3cuou245tr5f, f0) == 0 && offsetof(gm_cs3cuou245tr5f, f1) == 1 && offsetof(gm_cs3cuou245tr5f, f2) == 2, "layout of `Restr`");
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tl874t2atnlh3 v1; } f1; } gm_t0u0j6voh3loe;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t f2; uint8_t p3[6]; gm_b16_8 f3; void * f4; void * f5; gm_tl874t2atnlh3 f6; uint8_t pe[4]; } gm_t24301fas1b2a;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { void * f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t63o49kghhc9t;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t f2; uint8_t p3[6]; void * f3; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tf2orqcrphmek;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { void * f0; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tiacef8jroje2;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v1; } f1; } gm_tpvsmearkkqf7;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v1; } f1; } gm_tt7ek1a8bopcl;
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0u0j6voh3loe) == 16 && _Alignof(gm_t0u0j6voh3loe) == 4 && offsetof(gm_t0u0j6voh3loe, f0) == 0 && offsetof(gm_t0u0j6voh3loe, f1) == 4, "layout of `Abort!Span`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t24301fas1b2a) == 72 && _Alignof(gm_t24301fas1b2a) == 8 && offsetof(gm_t24301fas1b2a, f0) == 0 && offsetof(gm_t24301fas1b2a, f1) == 16 && offsetof(gm_t24301fas1b2a, f2) == 17 && offsetof(gm_t24301fas1b2a, f3) == 24 && offsetof(gm_t24301fas1b2a, f4) == 40 && offsetof(gm_t24301fas1b2a, f5) == 48 && offsetof(gm_t24301fas1b2a, f6) == 56, "layout of `FieldDecl`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t9qkh0rsooc8d v1; void * v2; void * v3; gm_tibupt4dmcqai v4; gm_b16_8 v5; gm_b16_8 v6; gm_t9qkh0rsooc8d v7; } f1; } gm_t3fcbuehh3bs2;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v1; } f1; } gm_t4jn8fl3lmk5k;
_Static_assert(sizeof(gm_t63o49kghhc9t) == 24 && _Alignof(gm_t63o49kghhc9t) == 8 && offsetof(gm_t63o49kghhc9t, f0) == 0 && offsetof(gm_t63o49kghhc9t, f1) == 8, "layout of `Spread`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
typedef struct { void * f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t7bjbmukv26e7;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
typedef struct { gm_t08olq97rscn3 f0; gm_b16_8 f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t99vmhfllumbh;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { gm_t08olq97rscn3 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_b16_8 f2; void * f3; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tema2sg9jt2g9;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tf2orqcrphmek) == 56 && _Alignof(gm_tf2orqcrphmek) == 8 && offsetof(gm_tf2orqcrphmek, f0) == 0 && offsetof(gm_tf2orqcrphmek, f1) == 16 && offsetof(gm_tf2orqcrphmek, f2) == 17 && offsetof(gm_tf2orqcrphmek, f3) == 24 && offsetof(gm_tf2orqcrphmek, f4) == 32 && offsetof(gm_tf2orqcrphmek, f5) == 40, "layout of `Param`");
typedef struct { void * f0; gm_th2lqbo77pvsc f1; gm_b16_8 f2; gm_b16_8 f3; gm_tl874t2atnlh3 f4; uint8_t pe[4]; } gm_tg8732ngbnf0p;
typedef struct { gm_th2lqbo77pvsc f0; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_th0lu7is1il78;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_th2lqbo77pvsc v1; } f1; } gm_thk954m1ol1ig;
_Static_assert(sizeof(gm_tiacef8jroje2) == 40 && _Alignof(gm_tiacef8jroje2) == 8 && offsetof(gm_tiacef8jroje2, f0) == 0 && offsetof(gm_tiacef8jroje2, f1) == 8 && offsetof(gm_tiacef8jroje2, f2) == 24, "layout of `MatchExpr`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
typedef struct { gm_th2lqbo77pvsc f0; gm_b16_8 f1; gm_b16_8 f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tj7j8jssama8n;
typedef struct { gm_tibupt4dmcqai f0; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tjbbfnqt6296n;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tkacitepg5fk0;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; void * f2; gm_th2lqbo77pvsc f3; gm_tl874t2atnlh3 f4; uint8_t pe[4]; } gm_tlivgedjs5ps3;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tnljbma3s3h16;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_tpvsmearkkqf7) == 2 && _Alignof(gm_tpvsmearkkqf7) == 1 && offsetof(gm_tpvsmearkkqf7, f0) == 0 && offsetof(gm_tpvsmearkkqf7, f1) == 1, "layout of `Abort!Visibility`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; } gm_ts686ckv8ehm2;
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tt7ek1a8bopcl) == 24 && _Alignof(gm_tt7ek1a8bopcl) == 8 && offsetof(gm_tt7ek1a8bopcl, f0) == 0 && offsetof(gm_tt7ek1a8bopcl, f1) == 8, "layout of `Abort![]Attribute`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_t3fcbuehh3bs2 f1; } gm_t23tohc57ebhi;
_Static_assert(sizeof(gm_t3fcbuehh3bs2) == 32 && _Alignof(gm_t3fcbuehh3bs2) == 8 && offsetof(gm_t3fcbuehh3bs2, f0) == 0 && offsetof(gm_t3fcbuehh3bs2, f1) == 8, "layout of `TokenKind`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t4jn8fl3lmk5k) == 40 && _Alignof(gm_t4jn8fl3lmk5k) == 8 && offsetof(gm_t4jn8fl3lmk5k, f0) == 0 && offsetof(gm_t4jn8fl3lmk5k, f1) == 8, "layout of `Abort!Ident`");
typedef struct { gm_t08olq97rscn3 f0; gm_tlivgedjs5ps3 f1; } gm_t70h2c775g4n7;
_Static_assert(sizeof(gm_t7bjbmukv26e7) == 64 && _Alignof(gm_t7bjbmukv26e7) == 8 && offsetof(gm_t7bjbmukv26e7, f0) == 0 && offsetof(gm_t7bjbmukv26e7, f1) == 8 && offsetof(gm_t7bjbmukv26e7, f2) == 24 && offsetof(gm_t7bjbmukv26e7, f3) == 48, "layout of `WhenItems`");
_Static_assert(sizeof(gm_t99vmhfllumbh) == 72 && _Alignof(gm_t99vmhfllumbh) == 8 && offsetof(gm_t99vmhfllumbh, f0) == 0 && offsetof(gm_t99vmhfllumbh, f1) == 32 && offsetof(gm_t99vmhfllumbh, f2) == 48 && offsetof(gm_t99vmhfllumbh, f3) == 56, "layout of `Clause`");
typedef struct { gm_t99vmhfllumbh f0; uint8_t f1; uint8_t pe[7]; } gm_tb4hkl1mgr4f8;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tema2sg9jt2g9 v1; } f1; } gm_tc8nsbqg6knif;
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
typedef struct { gm_tkacitepg5fk0 f0; uint8_t f1; uint8_t pe[7]; } gm_tcus0chk5r9uq;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tlivgedjs5ps3 v1; } f1; } gm_tdmdfjrg7d59n;
_Static_assert(sizeof(gm_tema2sg9jt2g9) == 88 && _Alignof(gm_tema2sg9jt2g9) == 8 && offsetof(gm_tema2sg9jt2g9, f0) == 0 && offsetof(gm_tema2sg9jt2g9, f1) == 32 && offsetof(gm_tema2sg9jt2g9, f2) == 40 && offsetof(gm_tema2sg9jt2g9, f3) == 56 && offsetof(gm_tema2sg9jt2g9, f4) == 64 && offsetof(gm_tema2sg9jt2g9, f5) == 72, "layout of `OpDecl`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t24301fas1b2a v0; gm_t7bjbmukv26e7 v1; } f1; } gm_tfc3oljlofib6;
_Static_assert(sizeof(gm_tg8732ngbnf0p) == 80 && _Alignof(gm_tg8732ngbnf0p) == 8 && offsetof(gm_tg8732ngbnf0p, f0) == 0 && offsetof(gm_tg8732ngbnf0p, f1) == 8 && offsetof(gm_tg8732ngbnf0p, f2) == 32 && offsetof(gm_tg8732ngbnf0p, f3) == 48 && offsetof(gm_tg8732ngbnf0p, f4) == 64, "layout of `UnionLit`");
_Static_assert(sizeof(gm_th0lu7is1il78) == 56 && _Alignof(gm_th0lu7is1il78) == 8 && offsetof(gm_th0lu7is1il78, f0) == 0 && offsetof(gm_th0lu7is1il78, f1) == 24 && offsetof(gm_th0lu7is1il78, f2) == 40, "layout of `EffectLit`");
_Static_assert(sizeof(gm_thk954m1ol1ig) == 32 && _Alignof(gm_thk954m1ol1ig) == 8 && offsetof(gm_thk954m1ol1ig, f0) == 0 && offsetof(gm_thk954m1ol1ig, f1) == 8, "layout of `Abort!CallArgs`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
_Static_assert(sizeof(gm_tj7j8jssama8n) == 72 && _Alignof(gm_tj7j8jssama8n) == 8 && offsetof(gm_tj7j8jssama8n, f0) == 0 && offsetof(gm_tj7j8jssama8n, f1) == 24 && offsetof(gm_tj7j8jssama8n, f2) == 40 && offsetof(gm_tj7j8jssama8n, f3) == 56, "layout of `StructLit`");
_Static_assert(sizeof(gm_tjbbfnqt6296n) == 56 && _Alignof(gm_tjbbfnqt6296n) == 8 && offsetof(gm_tjbbfnqt6296n, f0) == 0 && offsetof(gm_tjbbfnqt6296n, f1) == 24 && offsetof(gm_tjbbfnqt6296n, f2) == 40, "layout of `ForeignBlock`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tkacitepg5fk0) == 72 && _Alignof(gm_tkacitepg5fk0) == 8 && offsetof(gm_tkacitepg5fk0, f0) == 0 && offsetof(gm_tkacitepg5fk0, f1) == 32 && offsetof(gm_tkacitepg5fk0, f2) == 56, "layout of `Attribute`");
_Static_assert(sizeof(gm_tlivgedjs5ps3) == 72 && _Alignof(gm_tlivgedjs5ps3) == 8 && offsetof(gm_tlivgedjs5ps3, f0) == 0 && offsetof(gm_tlivgedjs5ps3, f1) == 16 && offsetof(gm_tlivgedjs5ps3, f2) == 24 && offsetof(gm_tlivgedjs5ps3, f3) == 32 && offsetof(gm_tlivgedjs5ps3, f4) == 56, "layout of `FnSig`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tm4pc0emhrv1g;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tnljbma3s3h16 v0; gm_t7bjbmukv26e7 v1; gm_t63o49kghhc9t v2; } f1; } gm_tnc9an6m64suj;
_Static_assert(sizeof(gm_tnljbma3s3h16) == 64 && _Alignof(gm_tnljbma3s3h16) == 8 && offsetof(gm_tnljbma3s3h16, f0) == 0 && offsetof(gm_tnljbma3s3h16, f1) == 32 && offsetof(gm_tnljbma3s3h16, f2) == 40 && offsetof(gm_tnljbma3s3h16, f3) == 48, "layout of `Variant`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_ts686ckv8ehm2) == 40 && _Alignof(gm_ts686ckv8ehm2) == 8 && offsetof(gm_ts686ckv8ehm2, f0) == 0 && offsetof(gm_ts686ckv8ehm2, f1) == 32, "layout of `(name: Ident, ty: ^Expr)`");
_Static_assert(sizeof(gm_t23tohc57ebhi) == 64 && _Alignof(gm_t23tohc57ebhi) == 8 && offsetof(gm_t23tohc57ebhi, f0) == 0 && offsetof(gm_t23tohc57ebhi, f1) == 32, "layout of `(TokenKind, TokenKind)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tfc3oljlofib6 v1; } f1; } gm_t6gdobsbntbpm;
_Static_assert(sizeof(gm_t70h2c775g4n7) == 104 && _Alignof(gm_t70h2c775g4n7) == 8 && offsetof(gm_t70h2c775g4n7, f0) == 0 && offsetof(gm_t70h2c775g4n7, f1) == 32, "layout of `(name: Ident, sig: FnSig)`");
_Static_assert(sizeof(gm_tb4hkl1mgr4f8) == 80 && _Alignof(gm_tb4hkl1mgr4f8) == 8 && offsetof(gm_tb4hkl1mgr4f8, f0) == 0 && offsetof(gm_tb4hkl1mgr4f8, f1) == 72, "layout of `ParsedClause`");
_Static_assert(sizeof(gm_tc8nsbqg6knif) == 96 && _Alignof(gm_tc8nsbqg6knif) == 8 && offsetof(gm_tc8nsbqg6knif, f0) == 0 && offsetof(gm_tc8nsbqg6knif, f1) == 8, "layout of `Abort!OpDecl`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tcus0chk5r9uq) == 80 && _Alignof(gm_tcus0chk5r9uq) == 8 && offsetof(gm_tcus0chk5r9uq, f0) == 0 && offsetof(gm_tcus0chk5r9uq, f1) == 72, "layout of `?Attribute`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tb4hkl1mgr4f8 v1; } f1; } gm_td118bo862g2q;
_Static_assert(sizeof(gm_tdmdfjrg7d59n) == 80 && _Alignof(gm_tdmdfjrg7d59n) == 8 && offsetof(gm_tdmdfjrg7d59n, f0) == 0 && offsetof(gm_tdmdfjrg7d59n, f1) == 8, "layout of `Abort!FnSig`");
_Static_assert(sizeof(gm_tfc3oljlofib6) == 80 && _Alignof(gm_tfc3oljlofib6) == 8 && offsetof(gm_tfc3oljlofib6, f0) == 0 && offsetof(gm_tfc3oljlofib6, f1) == 8, "layout of `StructMember`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t70h2c775g4n7 v0; gm_ts686ckv8ehm2 v1; } f1; } gm_tg69e9d4krfe7;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tm4pc0emhrv1g) == 48 && _Alignof(gm_tm4pc0emhrv1g) == 8 && offsetof(gm_tm4pc0emhrv1g, f0) == 0 && offsetof(gm_tm4pc0emhrv1g, f1) == 32, "layout of `Token`");
_Static_assert(sizeof(gm_tnc9an6m64suj) == 72 && _Alignof(gm_tnc9an6m64suj) == 8 && offsetof(gm_tnc9an6m64suj, f0) == 0 && offsetof(gm_tnc9an6m64suj, f1) == 8, "layout of `UnionMember`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tnc9an6m64suj v1; } f1; } gm_tqkrpoda7f1eu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
_Static_assert(sizeof(gm_t6gdobsbntbpm) == 88 && _Alignof(gm_t6gdobsbntbpm) == 8 && offsetof(gm_t6gdobsbntbpm, f0) == 0 && offsetof(gm_t6gdobsbntbpm, f1) == 8, "layout of `Abort!StructMember`");
typedef struct { gm_b16_8 f0; gm_tg69e9d4krfe7 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t7rh4gj19r55v;
_Static_assert(sizeof(gm_td118bo862g2q) == 88 && _Alignof(gm_td118bo862g2q) == 8 && offsetof(gm_td118bo862g2q, f0) == 0 && offsetof(gm_td118bo862g2q, f1) == 8, "layout of `Abort!ParsedClause`");
_Static_assert(sizeof(gm_tg69e9d4krfe7) == 112 && _Alignof(gm_tg69e9d4krfe7) == 8 && offsetof(gm_tg69e9d4krfe7, f0) == 0 && offsetof(gm_tg69e9d4krfe7, f1) == 8, "layout of `ForeignMemberKind`");
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_tqkrpoda7f1eu) == 80 && _Alignof(gm_tqkrpoda7f1eu) == 8 && offsetof(gm_tqkrpoda7f1eu, f0) == 0 && offsetof(gm_tqkrpoda7f1eu, f1) == 8, "layout of `Abort!UnionMember`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v1; } f1; } gm_t5asan7c3lidi;
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
typedef struct { gm_t1s75i08qtptd f0; gm_t5si4verbkncp f1; uint8_t f2; uint8_t pe[7]; } gm_t73fjcitlc1g0;
_Static_assert(sizeof(gm_t7rh4gj19r55v) == 144 && _Alignof(gm_t7rh4gj19r55v) == 8 && offsetof(gm_t7rh4gj19r55v, f0) == 0 && offsetof(gm_t7rh4gj19r55v, f1) == 16 && offsetof(gm_t7rh4gj19r55v, f2) == 128, "layout of `ForeignMember`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t7rh4gj19r55v v1; } f1; } gm_tspns3qg8u35u;
_Static_assert(sizeof(gm_t5asan7c3lidi) == 104 && _Alignof(gm_t5asan7c3lidi) == 8 && offsetof(gm_t5asan7c3lidi, f0) == 0 && offsetof(gm_t5asan7c3lidi, f1) == 8, "layout of `Abort!Expr`");
_Static_assert(sizeof(gm_t73fjcitlc1g0) == 144 && _Alignof(gm_t73fjcitlc1g0) == 8 && offsetof(gm_t73fjcitlc1g0, f0) == 0 && offsetof(gm_t73fjcitlc1g0, f1) == 40 && offsetof(gm_t73fjcitlc1g0, f2) == 136, "layout of `TupleElem`");
_Static_assert(sizeof(gm_tspns3qg8u35u) == 152 && _Alignof(gm_tspns3qg8u35u) == 8 && offsetof(gm_tspns3qg8u35u, f0) == 0 && offsetof(gm_tspns3qg8u35u, f1) == 8, "layout of `Abort!ForeignMember`");
struct gm_fr_at_54906rm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_eof_ebcpkv0 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_kw_p0r3sr9 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_word_18dnh5f {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_box_j4urmed {
    gm_frame h;
    gm_t5si4verbkncp l0; /* e */
    void * ret;
};
struct gm_fr_bump_q2i40re {
    gm_frame h;
    gm_tm4pc0emhrv1g l1; /* t */
    gm_tm4pc0emhrv1g ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deny_in_head_06d9o22 {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_eat_kw_tvv0v3e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_eat_qmock9g {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_empty_slice_3jt8vgk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_65q32rn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8ckfo47 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_atlcs4j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d53jqcq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_flce2bb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ppj8ikt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_u4e74ha {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ure7n5c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_expected_5famfb9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fail_e5kqpus {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_5uu3m89 {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_fn_g03fttu {
    gm_frame h;
    gm_tb4hkl1mgr4f8 l0; /* c */
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_fn_k9gnssn {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_fn_mgo9rj5 {
    gm_frame h;
    gm_tfc3oljlofib6 l0; /* m */
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_fn_tu3vj8s {
    gm_frame h;
    gm_tnc9an6m64suj l0; /* m */
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_format_3nkc0o4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_681ria4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_iqcmufv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_kind_k239kpg {
    gm_frame h;
    gm_t3fcbuehh3bs2 ret;
};
struct gm_fr_list_18sm81j {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_3odrho7 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_89j9i66 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_fvvkq82 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_g2q4cds {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_mho6jfm {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ps4qcsk {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s24cnj6 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lo_fp82gt4 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_members_oq7gs8i {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_mk_expr_53qj7nd {
    gm_frame h;
    gm_tgred596vnmpr l1; /* k */
    gm_t5si4verbkncp ret;
};
struct gm_fr_next_id_a7upaf4 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_nth_c0r2nvs {
    gm_frame h;
    gm_t3fcbuehh3bs2 ret;
};
struct gm_fr_nth_is_3fgqmcb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_paren_has_colon_oeh66f1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_paren_is_param_list_0bbahvv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_parse_clause_cqi8t7k {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* params */
    gm_t5si4verbkncp l5; /* body */
    gm_td118bo862g2q ret;
};
struct gm_fr_parse_clauses_2n3uc9a {
    gm_frame h;
    void * l0; /* p */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_parse_decl_params_ftnplpo {
    gm_frame h;
    gm_tf2orqcrphmek l4; /* param */
    gm_tt7ek1a8bopcl ret;
};
struct gm_fr_parse_effect_lit_cqei081 {
    gm_frame h;
    void * l0; /* p */
    gm_trqfvmjtt4sij l3; /* ops */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_effect_ref_8cmc20n {
    gm_frame h;
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_enum_lit_mkbb9c6 {
    gm_frame h;
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_enum_member_14c8lv3 {
    gm_frame h;
    gm_tqkrpoda7f1eu ret;
};
struct gm_fr_parse_enum_members_ghjk74u {
    gm_frame h;
    void * l0; /* p */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_parse_foreign_l4091na {
    gm_frame h;
    void * l0; /* p */
    gm_trqfvmjtt4sij l3; /* ms */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_foreign_member_rjqa59g {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* attrs */
    gm_tkacitepg5fk0 l7; /* a */
    gm_tlivgedjs5ps3 l11; /* sig */
    gm_tspns3qg8u35u ret;
};
struct gm_fr_parse_handler_lit_1nkojsu {
    gm_frame h;
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_op_decl_681ptb5 {
    gm_frame h;
    gm_tc8nsbqg6knif ret;
};
struct gm_fr_parse_payload_vjr72b5 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* elems */
    gm_trqfvmjtt4sij l5; /* names */
    gm_t5si4verbkncp l6; /* ty */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_struct_lit_86pp62c {
    gm_frame h;
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_struct_member_7aem2to {
    gm_frame h;
    gm_tkacitepg5fk0 l3; /* a */
    gm_trqfvmjtt4sij l6; /* names */
    gm_t6gdobsbntbpm ret;
};
struct gm_fr_parse_struct_members_rj26glk {
    gm_frame h;
    void * l0; /* p */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_parse_struct_when_4imfqc2 {
    gm_frame h;
    gm_t6gdobsbntbpm ret;
};
struct gm_fr_parse_untagged_union_6vrru2r {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* ms */
    gm_tfc3oljlofib6 l8; /* f */
    gm_t24301fas1b2a l9; /* fd */
    gm_t7bjbmukv26e7 l13; /* w */
    gm_t5si4verbkncp l15; /* u */
    gm_trqfvmjtt4sij l16; /* attrs */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_push_8isgrsr {
    gm_frame h;
    gm_t7rh4gj19r55v l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_9cfi95o {
    gm_frame h;
    gm_tkacitepg5fk0 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_a7r9dj6 {
    gm_frame h;
    gm_tfc3oljlofib6 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_imcrlr1 {
    gm_frame h;
    gm_tnc9an6m64suj l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_l8mrumu {
    gm_frame h;
    gm_t73fjcitlc1g0 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_mnuql9a {
    gm_frame h;
    gm_tema2sg9jt2g9 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_np5t726 {
    gm_frame h;
    gm_t99vmhfllumbh l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_s5rtia7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_47d6kh3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_4f94rgu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_dalnia1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_jjvqg83 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_l8tefld {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ljd0ph4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_mpcpo9p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_pm9nn7e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_djvi2hf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_set_restr_p85qqmv {
    gm_frame h;
    gm_toh0ootodhjue ret;
};
struct gm_fr_span_bm4ll8d {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_span_from_1sqap0o {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_tok_ai6sc12 {
    gm_frame h;
    void * ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq2ceic3f8rp(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbdg26q4aml(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbihgc69jv3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqk7n1cdvnss(const uint8_t *a, const uint8_t *b);
inline bool gm_eqpa2btif7eh(const uint8_t *a, const uint8_t *b);
inline bool gm_eqrv7v3j3o54(const uint8_t *a, const uint8_t *b);
inline bool gm_eqt7ftn1841u(const uint8_t *a, const uint8_t *b);
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) uint8_t gm_f_at_54906rm(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) uint8_t gm_f_at_eof_ebcpkv0(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_at_kw_p0r3sr9(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) uint8_t gm_f_at_word_18dnh5f(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_bump_q2i40re(void *gm_out, void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_deny_in_head_06d9o22(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_deny_in_head_06d9o22_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_rhl0asi(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_rhl0asi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_eat_kw_tvv0v3e(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) uint8_t gm_f_eat_qmock9g(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3jt8vgk(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_65q32rn(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8ckfo47(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atlcs4j(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d53jqcq(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_flce2bb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ppj8ikt(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_u4e74ha(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ure7n5c(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_member_14ofua7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint8_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t0u0j6voh3loe gm_f_expect_ijgfrs1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t0u0j6voh3loe gm_f_expect_ijgfrs1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fail_diag_u0q4kp3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fail_diag_u0q4kp3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_5uu3m89(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_g03fttu(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_k9gnssn(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_mgo9rj5(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_tu3vj8s(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3nkc0o4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iqcmufv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iqcmufv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_kind_k239kpg(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_list_18sm81j(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_18sm81j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_3odrho7(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_3odrho7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_89j9i66(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_89j9i66_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fvvkq82(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_g2q4cds(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_g2q4cds_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_mho6jfm(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ps4qcsk(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ps4qcsk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s24cnj6(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s24cnj6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) uint32_t gm_f_lo_fp82gt4(void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_members_oq7gs8i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_members_oq7gs8i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_closure a2);
inline __attribute__((aligned(4))) void gm_f_mk_expr_53qj7nd(void *gm_out, void * a0, const void * a1, gm_cseahvg8v7p0vs a2);
__attribute__((aligned(4))) void * gm_f_new_asf83v8(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_asf83v8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ejgnaq4(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ejgnaq4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_hq21sop(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_hq21sop_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_jpqes5m(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_jpqes5m_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_jrcm1co(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_jrcm1co_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_next_id_a7upaf4(void * a0);
inline __attribute__((aligned(4))) void gm_f_nth_c0r2nvs(void *gm_out, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_3fgqmcb(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) uint8_t gm_f_nth_is_name_oqhoobd(void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_paren_has_colon_oeh66f1(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_paren_is_param_list_0bbahvv(void * a0);
__attribute__((aligned(4))) void gm_f_parse_attrs_imvfdlq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_clause_cqi8t7k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_clauses_2n3uc9a(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_clauses_2n3uc9a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_decl_ident_31rb1id(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_decl_params_ftnplpo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_decl_params_ftnplpo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_effect_lit_cqei081(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_effect_lit_cqei081_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_effect_ref_8cmc20n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_effect_ref_8cmc20n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_enum_lit_mkbb9c6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_enum_lit_mkbb9c6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_enum_member_14c8lv3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_enum_members_ghjk74u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_enum_members_ghjk74u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_expr_bkb2n6e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_fn_type_sig_jrv5v82(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_parse_foreign_l4091na(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_foreign_l4091na_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_foreign_member_rjqa59g(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_handler_lit_1nkojsu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_handler_lit_1nkojsu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_head_expr_6sofdhn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_name_figjvbe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_op_decl_681ptb5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_params_3g43t5f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_params_3g43t5f_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_payload_vjr72b5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_postfix_ao4kstr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_parse_postfix_ao4kstr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_parse_seq_expr_6up60aa(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_struct_lit_86pp62c(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_struct_lit_86pp62c_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_struct_member_7aem2to(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_struct_members_rj26glk(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_struct_members_rj26glk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_struct_when_4imfqc2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_2m93dtq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_in_bvi7uav(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_toh0ootodhjue a1);
__attribute__((aligned(4))) void gm_f_parse_type_in_bvi7uav_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_toh0ootodhjue a1);
__attribute__((aligned(4))) void gm_f_parse_untagged_union_6vrru2r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_untagged_union_6vrru2r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_tpvsmearkkqf7 gm_f_parse_visibility_j571nt0(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_where_opt_a5p2ja6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_where_opt_a5p2ja6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8isgrsr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9cfi95o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9cfi95o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_a7r9dj6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_imcrlr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_imcrlr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l8mrumu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mnuql9a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_np5t726(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5rtia7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_recover_from_mjv4u61(void * a0, uint64_t a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_47d6kh3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4f94rgu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dalnia1(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_jjvqg83(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_jjvqg83_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_l8tefld(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ljd0ph4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mpcpo9p(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mpcpo9p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_pm9nn7e(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_cs3cuou245tr5f gm_f_set_restr_p85qqmv(void * a0, gm_cs3cuou245tr5f a1);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_bm4ll8d(void * a0);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_from_1sqap0o(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_starts_block_like_8e0988t(void * a0);
inline __attribute__((aligned(4))) void * gm_f_tok_ai6sc12(void * a0);
extern const gm_k1c23houpq5_t gm_k1c23houpq5[1] __attribute__((aligned(8)));
extern const gm_k26087qrbis_t gm_k26087qrbis[1] __attribute__((aligned(8)));
extern const gm_k4r4naur081_t gm_k4r4naur081[1] __attribute__((aligned(8)));
extern const gm_k5e1r4pi5oj_t gm_k5e1r4pi5oj[1] __attribute__((aligned(8)));
extern const gm_k5mdrompu9b_t gm_k5mdrompu9b[1] __attribute__((aligned(8)));
extern const gm_khrsvrpqlfg_t gm_khrsvrpqlfg[1] __attribute__((aligned(8)));
extern const gm_klmin0lakrd_t gm_klmin0lakrd[1] __attribute__((aligned(8)));
extern const uint8_t gm_s01mi6tf86obv[13];
extern const uint8_t gm_s1757p1g7h4me[42];
extern const uint8_t gm_s244ts3klchej[25];
extern const uint8_t gm_s2jg45h85jjgj[37];
extern const uint8_t gm_s2pa39hqq5hrk[12];
extern const uint8_t gm_s3qnfqte7c8r2[35];
extern const uint8_t gm_s476hgsnn8633[47];
extern const uint8_t gm_s5om28rj8ddf9[28];
extern const uint8_t gm_s70nlbtnmugoc[10];
extern const uint8_t gm_s8l7qb8s3942u[35];
extern const uint8_t gm_s8qn6r2vquv2d[24];
extern const uint8_t gm_s97q11qpdjac4[16];
extern const uint8_t gm_s9b8bk12k1acq[53];
extern const uint8_t gm_sa0amdcmvej1l[14];
extern const uint8_t gm_sa4plaoqbs4lg[21];
extern const uint8_t gm_saab9e9ochkfq[56];
extern const uint8_t gm_sac45tip59t28[26];
extern const uint8_t gm_saf3o40admn10[25];
extern const uint8_t gm_sapag1m4a00vt[16];
extern const uint8_t gm_saqb7i299utsd[18];
extern const uint8_t gm_sarnmielr3qeu[83];
extern const uint8_t gm_sauu2s1pbjqsh[11];
extern const uint8_t gm_sb3efvtufksie[37];
extern const uint8_t gm_sbsjrunf4id25[12];
extern const uint8_t gm_scmbb8a9enevr[16];
extern const uint8_t gm_scmob1k27904r[25];
extern const uint8_t gm_se7h6nse0tc33[26];
extern const uint8_t gm_se84lb2ddmuai[21];
extern const uint8_t gm_semavgcmso3pp[33];
extern const uint8_t gm_sfiqishktrbg2[27];
extern const uint8_t gm_sfuh3dki1la7r[32];
extern const uint8_t gm_sh4j9m5v9u1gn[34];
extern const uint8_t gm_shhtc33mlfd4u[31];
extern const uint8_t gm_si5ddoul1aupc[46];
extern const uint8_t gm_sil55316v69r8[23];
extern const uint8_t gm_skprsag8qovlp[22];
extern const uint8_t gm_skusvrbuvvp37[13];
extern const uint8_t gm_sl34v6fvasecs[31];
extern const uint8_t gm_slgf61fmeeof0[28];
extern const uint8_t gm_smglbbtmdmip2[6];
extern const uint8_t gm_snud2jia3fe8d[18];
extern const uint8_t gm_sombnbe01pd71[10];
extern const uint8_t gm_sptnm8c6c52dr[7];
extern const uint8_t gm_sqi8p231a61h6[12];
extern const uint8_t gm_sqsb0jek355o9[17];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src8m8lg034q48k[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcuiab49hlgv7g[];
extern const uint8_t gm_sri0h4dm5d3ul[17];
extern const uint8_t gm_srk1d80eamfhd[15];
extern const uint8_t gm_stjafkt8gs4e7[13];
extern const uint8_t gm_sucoj11hr978o[14];
extern const uint8_t gm_suuv0qpi4v4e4[8];
extern const uint8_t gm_svdsal9bavsj8[21];
extern const uint8_t gm_svtkcim3vundp[18];
extern const gm_tmpl gm_tplfe6giveqr9e1;
extern const gm_tmpl gm_tplg2qlrjk1sunc;
extern const gm_tmpl gm_tpljtd2ora02kne;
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
inline __attribute__((aligned(4))) uint8_t gm_f_at_54906rm(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_54906rm F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t3fcbuehh3bs2 t3;
    gm_f_kind_k239kpg((void *)&t3, t2);
    gm_t9qkh0rsooc8d t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t6 = (uint8_t)(t5 == ((uint8_t)8ULL));
    if (t6) {
        gm_t9qkh0rsooc8d t7 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t3) + 8));
        t6 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t7), ((uint8_t *)&t4));
    }
    uint8_t t8 = (uint8_t)(t6);
    gm_t3fcbuehh3bs2 t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)8ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t9 + 8), t4);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_at_eof_ebcpkv0(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_eof_ebcpkv0 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t3fcbuehh3bs2 t3;
    gm_f_kind_k239kpg((void *)&t3, t2);
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t5 = (uint8_t)((t4 == ((uint8_t)9ULL)));
    gm_t3fcbuehh3bs2 t6;
    GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t6 + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&t6 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t6 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)9ULL));
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_at_kw_p0r3sr9(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_kw_p0r3sr9 F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t3fcbuehh3bs2 t3;
    gm_f_kind_k239kpg((void *)&t3, t2);
    gm_t9qkh0rsooc8d t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t6 = (uint8_t)(t5 == ((uint8_t)2ULL));
    if (t6) {
        gm_t9qkh0rsooc8d t7 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t3) + 8));
        t6 = (uint8_t)gm_eq2ceic3f8rp(((uint8_t *)&t7), ((uint8_t *)&t4));
    }
    uint8_t t8 = (uint8_t)(t6);
    gm_t3fcbuehh3bs2 t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)2ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t9 + 8), t4);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_at_word_18dnh5f(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_word_18dnh5f F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* word */
    gm_b16_8 gm_l2; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 135u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_t3fcbuehh3bs2 gm_l4;
    void * t5 = gm_l0;
    gm_f_nth_c0r2nvs((void *)&gm_l4, t5, ((uint64_t)0ULL));
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            gm_b16_8 t9 = gm_l2;
            gm_b16_8 t10 = gm_l1;
            uint8_t t11 = (gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
            gm_l3 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcuiab49hlgv7g, 173, 58);
    }
gm_lb1:;
    uint8_t t12 = gm_l3;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_box_j4urmed F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k5e1r4pi5oj)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t2;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_box_j4urmed F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_ve8bb01_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k5e1r4pi5oj)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t2;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_bump_q2i40re(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bump_q2i40re F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = gm_f_tok_ai6sc12(t2);
        memmove(((uint8_t *)&F.l1), ((uint8_t *)t3), 48);
    }
    {
        gm_t3fcbuehh3bs2 t4 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l1));
        uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
        uint8_t t6 = (uint8_t)(!(t5 == ((uint8_t)9ULL)));
        gm_t3fcbuehh3bs2 t7;
        GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)9ULL));
        if (t6) {
            void * t8 = gm_l0;
            void * t9 = gm_l0;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 72));
            uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)1ULL), &r11);
            if (o12) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 141, 9);
            uint64_t t13 = r11;
            GM_ST(uint64_t, (((uint8_t *)t8) + 72), t13);
            void * t14 = gm_l0;
            uint32_t t15 = GM_LD(uint32_t, ((((uint8_t *)&F.l1) + 32) + 8));
            GM_ST(uint32_t, (((uint8_t *)t14) + 80), t15);
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
        goto gm_fdone;
    }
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_deny_in_head_06d9o22(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_deny_in_head_06d9o22 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 128));
    if (t3) {
        void * t4 = gm_l0;
        void * t5 = gm_l0;
        gm_tl874t2atnlh3 t6 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t5));
        gm_b16_8 t7 = gm_l1;
        gm_tnpifv20irnph t8;
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t7);
        gm_b16_8 t9 = gm_f_format_3nkc0o4((void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t4, t6, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9qkh0rsooc8d t12;
        ((uint8_t *)&t12)[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&t12 + 1), GM_ZERO(gm_b0_1));
        F.ret = t12;
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t13;
    ((uint8_t *)&t13)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t13 + 1), GM_ZERO(gm_b0_1));
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_eat_kw_tvv0v3e(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eat_kw_tvv0v3e F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint8_t t4 = gm_f_at_kw_p0r3sr9(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    gm_tm4pc0emhrv1g t7;
    gm_f_bump_q2i40re((void *)&t7, t6);
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_eat_qmock9g(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eat_qmock9g F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint8_t t4 = gm_f_at_54906rm(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    gm_tm4pc0emhrv1g t7;
    gm_f_bump_q2i40re((void *)&t7, t6);
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3jt8vgk(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3jt8vgk F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_65q32rn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_65q32rn F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8ckfo47(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8ckfo47 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 144)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atlcs4j(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_atlcs4j F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d53jqcq(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_d53jqcq F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_flce2bb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_flce2bb F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ppj8ikt(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ppj8ikt F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_u4e74ha(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_u4e74ha F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ure7n5c(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ure7n5c F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 144)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_expected_5famfb9 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 188u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        gm_tl874t2atnlh3 t4 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t3));
        gm_b16_8 t5 = gm_l1;
        void * t6 = gm_l0;
        gm_t3fcbuehh3bs2 t7;
        gm_f_kind_k239kpg((void *)&t7, t6);
        gm_b16_8 t8 = gm_f_describe_rhl0asi((void *)NULL, cx, NULL, &t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b16_8 t10 = gm_f_format_681ria4((void *)NULL, cx, NULL, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b0_1 t12 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t2, t4, t11);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_expected_5famfb9 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 188u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        gm_tl874t2atnlh3 t4 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t3));
        gm_b16_8 t5 = gm_l1;
        void * t6 = gm_l0;
        gm_t3fcbuehh3bs2 t7;
        gm_f_kind_k239kpg((void *)&t7, t6);
        gm_b16_8 t8 = gm_f_describe_rhl0asi_sso7d0d((void *)NULL, cx, NULL, &t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b16_8 t10 = gm_f_format_681ria4_sso7d0d((void *)NULL, cx, NULL, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b0_1 t12 = gm_f_fail_e5kqpus_sso7d0d((void *)NULL, cx, NULL, t2, t4, t11);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_fail_e5kqpus F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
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
    gm_b0_1 t6 = gm_f_fail_diag_u0q4kp3((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_fail_e5kqpus F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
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
    gm_b0_1 t6 = gm_f_fail_diag_u0q4kp3_sso7d0d((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_k9gnssn(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_k9gnssn F;
    GM_STACK_CHECK(&F, 173u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tspns3qg8u35u gm_l0;
    {
        void * t2 = (void *)((uint8_t *)&((struct gm_fr_parse_foreign_l4091na *)((&F.h)->up))->l3);
        void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_foreign_l4091na *)((&F.h)->up))->l0));
        gm_f_parse_foreign_member_rjqa59g((void *)&gm_l0, (void *)NULL, cx, NULL, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t4 = (uint8_t)!((((uint8_t *)&gm_l0))[0] != 0);
        if (t4) {
        } else {
            gm_t9qkh0rsooc8d t5;
            ((uint8_t *)&t5)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&t5 + 1), GM_ZERO(gm_b0_1));
            F.ret = t5;
            goto gm_fret;
        }
        gm_b0_1 t6 = gm_f_push_8isgrsr((void *)NULL, cx, NULL, t2, &(*(gm_t7rh4gj19r55v *)(((uint8_t *)&gm_l0) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t9qkh0rsooc8d t7;
    ((uint8_t *)&t7)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t7 + 1), GM_ZERO(gm_b0_1));
    F.ret = t7;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3nkc0o4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3nkc0o4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1757p1g7h4me));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(41));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplg2qlrjk1sunc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_681ria4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skprsag8qovlp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljtd2ora02kne), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_681ria4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skprsag8qovlp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljtd2ora02kne), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iqcmufv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_iqcmufv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svdsal9bavsj8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfe6giveqr9e1), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iqcmufv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_iqcmufv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svdsal9bavsj8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfe6giveqr9e1), t3);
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
inline __attribute__((aligned(4))) void gm_f_kind_k239kpg(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_k239kpg F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_f_tok_ai6sc12(t2);
    memmove(gm_out, ((uint8_t *)t3), 32);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_18sm81j(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_18sm81j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_atlcs4j();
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
inline __attribute__((aligned(4))) void gm_f_list_18sm81j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_18sm81j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_atlcs4j();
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
inline __attribute__((aligned(4))) void gm_f_list_3odrho7(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_3odrho7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d53jqcq();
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
inline __attribute__((aligned(4))) void gm_f_list_3odrho7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_3odrho7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d53jqcq();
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
inline __attribute__((aligned(4))) void gm_f_list_89j9i66(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_89j9i66 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ppj8ikt();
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
inline __attribute__((aligned(4))) void gm_f_list_89j9i66_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_89j9i66 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ppj8ikt();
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
inline __attribute__((aligned(4))) void gm_f_list_fvvkq82(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fvvkq82 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8ckfo47();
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
inline __attribute__((aligned(4))) void gm_f_list_g2q4cds(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_g2q4cds F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_u4e74ha();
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
inline __attribute__((aligned(4))) void gm_f_list_g2q4cds_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_g2q4cds F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_u4e74ha();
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
inline __attribute__((aligned(4))) void gm_f_list_mho6jfm(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_mho6jfm F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_65q32rn();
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
inline __attribute__((aligned(4))) void gm_f_list_ps4qcsk(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ps4qcsk F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ure7n5c();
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
inline __attribute__((aligned(4))) void gm_f_list_ps4qcsk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ps4qcsk F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ure7n5c();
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
inline __attribute__((aligned(4))) void gm_f_list_s24cnj6(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s24cnj6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_flce2bb();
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
inline __attribute__((aligned(4))) void gm_f_list_s24cnj6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s24cnj6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_flce2bb();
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
inline __attribute__((aligned(4))) uint32_t gm_f_lo_fp82gt4(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lo_fp82gt4 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tl874t2atnlh3 gm_l1;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t2));
    gm_l1 = t3;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_mk_expr_53qj7nd(void *gm_out, void * a0, const void * a1, gm_cseahvg8v7p0vs a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mk_expr_53qj7nd F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l2; /* at */
    GM_STACK_CHECK_SHALLOW(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = GM_CONV(gm_tl874t2atnlh3, a2);
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_next_id_a7upaf4(t2);
    gm_tl874t2atnlh3 t4 = gm_l2;
    gm_tgred596vnmpr t5 = GM_LD(gm_tgred596vnmpr, ((uint8_t *)&F.l1));
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 92, 0);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 0), t3);
    GM_ST(gm_tgred596vnmpr, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 8), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 80), t4);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint32_t gm_f_next_id_a7upaf4(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_next_id_a7upaf4 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* id */
    void * gm_l2; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 100u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 56));
    uint32_t t4 = GM_LD(uint32_t, ((uint8_t *)t3));
    gm_l1 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 56));
    void * t7 = (void *)((uint8_t *)t6);
    gm_l2 = t7;
    void * t8 = gm_l2;
    void * t9 = gm_l2;
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)t9));
    uint32_t r11; bool o12 = __builtin_add_overflow(t10, ((uint32_t)1ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 375, 5);
    uint32_t t13 = r11;
    GM_ST(uint32_t, ((uint8_t *)t8), t13);
    uint32_t t14 = gm_l1;
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_nth_c0r2nvs(void *gm_out, void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nth_c0r2nvs F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 72));
    uint64_t t7 = gm_l1;
    uint64_t r8; bool o9 = __builtin_add_overflow(t6, t7, &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 130, 70);
    uint64_t t10 = r8;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 8) + 8));
    uint64_t x15 = t12;
    uint64_t r13 = (uint64_t)(x15 - ((uint64_t)1ULL)); bool o14 = r13 > x15;
    if (o14) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 130, 85);
    uint64_t t16 = r13;
    uint64_t t17 = (t10 < t16 ? t10 : t16);
    if ((uintptr_t)t17 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t17, t4, gm_srcuiab49hlgv7g, 130, 62);
    memmove(gm_out, (((uint8_t *)t3) + (uintptr_t)t17 * 48), 32);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_3fgqmcb(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nth_is_3fgqmcb F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* n */
    gm_t9qkh0rsooc8d gm_l2; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_t3fcbuehh3bs2 t4;
    gm_f_nth_c0r2nvs((void *)&t4, t2, t3);
    gm_t9qkh0rsooc8d t5 = gm_l2;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t7 = (uint8_t)(t6 == ((uint8_t)8ULL));
    if (t7) {
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t4) + 8));
        t7 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t8), ((uint8_t *)&t5));
    }
    uint8_t t9 = (uint8_t)(t7);
    gm_t3fcbuehh3bs2 t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t10 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)8ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t10 + 8), t5);
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_clauses_2n3uc9a(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_clauses_2n3uc9a F;
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_s24cnj6((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = F.l0;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s01mi6tf86obv));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(12));
    gm_closure t5 = ((gm_closure){(void *)gm_f_fn_g03fttu, (void *)&F.h, cx});
    gm_b0_1 t6 = gm_f_members_oq7gs8i((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    F.ret = t7;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_clauses_2n3uc9a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_clauses_2n3uc9a F;
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_s24cnj6_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = F.l0;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s01mi6tf86obv));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(12));
    gm_closure t5 = ((gm_closure){(void *)gm_f_fn_g03fttu, (void *)&F.h, cx});
    gm_b0_1 t6 = gm_f_members_oq7gs8i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    F.ret = t7;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_enum_members_ghjk74u(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_enum_members_ghjk74u F;
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_g2q4cds((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = F.l0;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sombnbe01pd71));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_closure t5 = ((gm_closure){(void *)gm_f_fn_tu3vj8s, (void *)&F.h, cx});
    gm_b0_1 t6 = gm_f_members_oq7gs8i((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    F.ret = t7;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_enum_members_ghjk74u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_enum_members_ghjk74u F;
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_g2q4cds_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = F.l0;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sombnbe01pd71));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_closure t5 = ((gm_closure){(void *)gm_f_fn_tu3vj8s, (void *)&F.h, cx});
    gm_b0_1 t6 = gm_f_members_oq7gs8i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    F.ret = t7;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_struct_members_rj26glk(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_struct_members_rj26glk F;
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_3odrho7((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = F.l0;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s2pa39hqq5hrk));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(11));
    gm_closure t5 = ((gm_closure){(void *)gm_f_fn_mgo9rj5, (void *)&F.h, cx});
    gm_b0_1 t6 = gm_f_members_oq7gs8i((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    F.ret = t7;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_struct_members_rj26glk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_struct_members_rj26glk F;
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_3odrho7_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = F.l0;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s2pa39hqq5hrk));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(11));
    gm_closure t5 = ((gm_closure){(void *)gm_f_fn_mgo9rj5, (void *)&F.h, cx});
    gm_b0_1 t6 = gm_f_members_oq7gs8i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    F.ret = t7;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8isgrsr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_8isgrsr F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ure7n5c();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_pm9nn7e((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 144), ((uint8_t *)&F.l1), 144);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 144)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9cfi95o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_9cfi95o F;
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
        gm_b16_8 t9 = gm_f_empty_slice_atlcs4j();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_jjvqg83((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)&F.l1), 72);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9cfi95o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_9cfi95o F;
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
        gm_b16_8 t9 = gm_f_empty_slice_atlcs4j();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_jjvqg83_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)&F.l1), 72);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_a7r9dj6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_a7r9dj6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_d53jqcq();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_dalnia1((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)a1), 80);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_imcrlr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_imcrlr1 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_u4e74ha();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_mpcpo9p((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)&F.l1), 72);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_imcrlr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_imcrlr1 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_u4e74ha();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_mpcpo9p_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)&F.l1), 72);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l8mrumu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l8mrumu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_8ckfo47();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_47d6kh3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 144), ((uint8_t *)a1), 144);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 144)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mnuql9a(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_mnuql9a F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ppj8ikt();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_l8tefld((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 88), ((uint8_t *)&F.l1), 88);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_np5t726(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_np5t726 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_flce2bb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4f94rgu((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5rtia7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_s5rtia7 F;
    void * gm_l0; /* l */
    gm_t08olq97rscn3 gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_65q32rn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ljd0ph4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)&gm_l1), 32);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_47d6kh3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_47d6kh3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)144ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4f94rgu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4f94rgu F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_dalnia1(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_dalnia1 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_jjvqg83(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_jjvqg83 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_jjvqg83_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_jjvqg83 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_l8tefld(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_l8tefld F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ljd0ph4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ljd0ph4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mpcpo9p(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_mpcpo9p F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mpcpo9p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_mpcpo9p F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_pm9nn7e(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_pm9nn7e F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)144ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_report_djvi2hf F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 136));
    uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 252, 5);
    uint64_t t7 = r5;
    GM_ST(uint64_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 64));
    gm_tl874t2atnlh3 t10 = gm_l1;
    gm_b16_8 t11 = gm_l2;
    gm_b0_1 t12 = gm_f_report_eardf07((void *)NULL, cx, NULL, t9, t10, t11);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_report_djvi2hf F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 136));
    uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 252, 5);
    uint64_t t7 = r5;
    GM_ST(uint64_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 64));
    gm_tl874t2atnlh3 t10 = gm_l1;
    gm_b16_8 t11 = gm_l2;
    gm_b0_1 t12 = gm_f_report_eardf07_sso7d0d((void *)NULL, cx, NULL, t9, t10, t11);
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
inline __attribute__((aligned(4))) gm_cs3cuou245tr5f gm_f_set_restr_p85qqmv(void * a0, gm_cs3cuou245tr5f a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_set_restr_p85qqmv F;
    void * gm_l0; /* p */
    gm_toh0ootodhjue gm_l1; /* r */
    gm_toh0ootodhjue gm_l2; /* old */
    GM_STACK_CHECK_SHALLOW(&F, 45u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_toh0ootodhjue, a1);
    void * t2 = gm_l0;
    gm_toh0ootodhjue t3 = GM_LD(gm_toh0ootodhjue, (((uint8_t *)t2) + 128));
    gm_l2 = t3;
    void * t4 = gm_l0;
    gm_toh0ootodhjue t5 = gm_l1;
    GM_ST(gm_toh0ootodhjue, (((uint8_t *)t4) + 128), t5);
    gm_toh0ootodhjue t6 = gm_l2;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cs3cuou245tr5f, F.ret);
gm_fprop:
    return GM_CONV(gm_cs3cuou245tr5f, F.ret);
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_bm4ll8d(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_bm4ll8d F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_f_tok_ai6sc12(t2);
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t3) + 32));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_from_1sqap0o(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_from_1sqap0o F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK_SHALLOW(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)t2));
    uint32_t t4 = gm_l1;
    void * t5 = gm_l0;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t5) + 80));
    uint32_t t7 = gm_l1;
    uint32_t t8 = (t6 > t7 ? t6 : t7);
    gm_tl874t2atnlh3 t9;
    GM_ST(uint32_t, ((uint8_t *)&t9 + 0), t3);
    GM_ST(uint32_t, ((uint8_t *)&t9 + 4), t4);
    GM_ST(uint32_t, ((uint8_t *)&t9 + 8), t8);
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
}
inline __attribute__((aligned(4))) void * gm_f_tok_ai6sc12(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tok_ai6sc12 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 72));
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 8) + 8));
    uint64_t x11 = t8;
    uint64_t r9 = (uint64_t)(x11 - ((uint64_t)1ULL)); bool o10 = r9 > x11;
    if (o10) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 126, 73);
    uint64_t t12 = r9;
    uint64_t t13 = (t6 < t12 ? t6 : t12);
    if ((uintptr_t)t13 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t13, t4, gm_srcuiab49hlgv7g, 126, 56);
    void * t14 = (void *)(((uint8_t *)t3) + (uintptr_t)t13 * 48);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_5uu3m89(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_5uu3m89 F;
    GM_STACK_CHECK(&F, 142u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tc8nsbqg6knif gm_l0;
    {
        void * t2 = (void *)((uint8_t *)&((struct gm_fr_parse_effect_lit_cqei081 *)((&F.h)->up))->l3);
        void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_effect_lit_cqei081 *)((&F.h)->up))->l0));
        gm_f_parse_op_decl_681ptb5((void *)&gm_l0, (void *)NULL, cx, NULL, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t4 = (uint8_t)!((((uint8_t *)&gm_l0))[0] != 0);
        if (t4) {
        } else {
            gm_t9qkh0rsooc8d t5;
            ((uint8_t *)&t5)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&t5 + 1), GM_ZERO(gm_b0_1));
            F.ret = t5;
            goto gm_fret;
        }
        gm_b0_1 t6 = gm_f_push_mnuql9a((void *)NULL, cx, NULL, t2, &(*(gm_tema2sg9jt2g9 *)(((uint8_t *)&gm_l0) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_effect_lit_cqei081 *)((&F.h)->up))->l0));
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sucoj11hr978o));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(13));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)57ULL));
    gm_b0_1 t10 = gm_f_end_member_14ofua7((void *)NULL, cx, NULL, t7, t9, ((uint8_t)0), t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9qkh0rsooc8d t11;
    ((uint8_t *)&t11)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t11 + 1), GM_ZERO(gm_b0_1));
    F.ret = t11;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_g03fttu(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_g03fttu F;
    GM_STACK_CHECK(&F, 135u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_td118bo862g2q gm_l1;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_clauses_2n3uc9a *)((&F.h)->up))->l0));
        gm_f_parse_clause_cqi8t7k((void *)&gm_l1, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t3) {
    } else {
        gm_t9qkh0rsooc8d t4;
        ((uint8_t *)&t4)[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&t4 + 1), GM_ZERO(gm_b0_1));
        F.ret = t4;
        goto gm_fret;
    }
    {
        memmove(((uint8_t *)&F.l0), (((uint8_t *)&gm_l1) + 8), 80);
    }
    {
        void * t5 = (void *)((uint8_t *)&((struct gm_fr_parse_clauses_2n3uc9a *)((&F.h)->up))->l1);
        gm_b0_1 t6 = gm_f_push_np5t726((void *)NULL, cx, NULL, t5, &(*(gm_t99vmhfllumbh *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_clauses_2n3uc9a *)((&F.h)->up))->l0));
    uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 72));
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(gm_sauu2s1pbjqsh));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(10));
    gm_t9qkh0rsooc8d t10;
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)57ULL));
    gm_b0_1 t11 = gm_f_end_member_14ofua7((void *)NULL, cx, NULL, t7, t10, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9qkh0rsooc8d t12;
    ((uint8_t *)&t12)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t12 + 1), GM_ZERO(gm_b0_1));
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
extern __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_k9gnssn(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_mgo9rj5(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_mgo9rj5 F;
    GM_STACK_CHECK(&F, 138u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t6gdobsbntbpm gm_l1;
    uint8_t gm_l2;
    {
        void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_struct_members_rj26glk *)((&F.h)->up))->l0));
        gm_f_parse_struct_member_7aem2to((void *)&gm_l1, (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t6) {
    } else {
        gm_t9qkh0rsooc8d t7;
        ((uint8_t *)&t7)[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&t7 + 1), GM_ZERO(gm_b0_1));
        F.ret = t7;
        goto gm_fret;
    }
    {
        memmove(((uint8_t *)&F.l0), (((uint8_t *)&gm_l1) + 8), 80);
    }
    {
        void * t8 = (void *)((uint8_t *)&((struct gm_fr_parse_struct_members_rj26glk *)((&F.h)->up))->l1);
        gm_b0_1 t9 = gm_f_push_a7r9dj6((void *)NULL, cx, NULL, t8, &(*(gm_tfc3oljlofib6 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t10 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_struct_members_rj26glk *)((&F.h)->up))->l0));
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)57ULL));
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)1ULL));
            if (!t13) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 61, 30);
    }
gm_lb1:;
    uint8_t t14 = gm_l2;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_s70nlbtnmugoc));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(9));
    gm_b0_1 t16 = gm_f_end_member_14ofua7((void *)NULL, cx, NULL, t10, t11, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9qkh0rsooc8d t17;
    ((uint8_t *)&t17)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t17 + 1), GM_ZERO(gm_b0_1));
    F.ret = t17;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_tu3vj8s(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_tu3vj8s F;
    GM_STACK_CHECK(&F, 130u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tqkrpoda7f1eu gm_l1;
    uint8_t gm_l2;
    {
        void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_enum_members_ghjk74u *)((&F.h)->up))->l0));
        gm_f_parse_enum_member_14c8lv3((void *)&gm_l1, (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t6) {
    } else {
        gm_t9qkh0rsooc8d t7;
        ((uint8_t *)&t7)[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&t7 + 1), GM_ZERO(gm_b0_1));
        F.ret = t7;
        goto gm_fret;
    }
    {
        memmove(((uint8_t *)&F.l0), (((uint8_t *)&gm_l1) + 8), 72);
    }
    {
        void * t8 = (void *)((uint8_t *)&((struct gm_fr_parse_enum_members_ghjk74u *)((&F.h)->up))->l1);
        gm_b0_1 t9 = gm_f_push_imcrlr1((void *)NULL, cx, NULL, t8, &(*(gm_tnc9an6m64suj *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t10 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_enum_members_ghjk74u *)((&F.h)->up))->l0));
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)57ULL));
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)1ULL));
            if (!t13) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 284, 30);
    }
gm_lb1:;
    uint8_t t14 = gm_l2;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sqi8p231a61h6));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(11));
    gm_b0_1 t16 = gm_f_end_member_14ofua7((void *)NULL, cx, NULL, t10, t11, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9qkh0rsooc8d t17;
    ((uint8_t *)&t17)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t17 + 1), GM_ZERO(gm_b0_1));
    F.ret = t17;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_members_oq7gs8i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_closure a2) {
    struct gm_fr_members_oq7gs8i F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* what */
    gm_closure gm_l2; /* body */
    gm_toh0ootodhjue gm_l3; /* old */
    uint64_t gm_l4; /* before */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l5;
    gm_t9qkh0rsooc8d gm_l6;
    {
        void * t10 = gm_l0;
        gm_toh0ootodhjue t11;
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t11 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t11 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t12 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t10, GM_CONV(gm_cs3cuou245tr5f, t11)));
        gm_l3 = t12;
        {
            for (;;) {
                if (!((uint8_t)1)) {
                    goto gm_lb2;
                }
                {
                    void * t13 = gm_l0;
                    gm_t9qkh0rsooc8d t14;
                    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)67ULL));
                    uint8_t t15 = gm_f_eat_qmock9g(t13, t14);
                    if (t15) {
                        goto gm_lb2;
                    }
                    void * t16 = gm_l0;
                    uint8_t t17 = gm_f_at_eof_ebcpkv0(t16);
                    if (t17) {
                        void * t18 = gm_l0;
                        gm_b16_8 t19 = gm_l1;
                        gm_tnpifv20irnph t20;
                        GM_ST(gm_b16_8, ((uint8_t *)&t20 + 0), t19);
                        gm_b16_8 t21 = gm_f_format_iqcmufv((void *)NULL, cx, NULL, t20);
                        if (gm_unw.kind) {
                            goto gm_ld9_1;
                        }
                        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
                        gm_b0_1 t23 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t18, t22);
                        if (gm_unw.kind) {
                            goto gm_ld9_1;
                        }
                        goto gm_lb2;
                    }
                    void * t24 = gm_l0;
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 72));
                    gm_l4 = t25;
                    gm_closure t26 = gm_l2;
                    gm_closure t27 = t26;
                    gm_node *ccx28 = t27.cx;
                    gm_node cn29; { gm_node *f = gm_find(cx, 587034433); if (f) { cn29 = *f; cn29.next = ccx28; ccx28 = &cn29; } }
                    void * t30 = t27.code;
                    gm_t9qkh0rsooc8d t31;
                    if (GM_PTR_TAGGED(t30)) {
                        t31 = ((gm_t9qkh0rsooc8d (*)(void))GM_PTR_UNTAG(t30))();
                    } else {
                        t31 = ((gm_t9qkh0rsooc8d (*)(void *, gm_node *, gm_node *))t30)(t27.env, ccx28, NULL);
                    }
                    if (gm_unw.kind) {
                        goto gm_ld9_1;
                    }
                    gm_l6 = t31;
                    {
                        {
                            uint8_t t32 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                            if (t32) {
                                goto gm_lb6;
                            }
                            gm_l5 = ((uint8_t)1);
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            gm_l5 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 31, 12);
                    }
gm_lb5:;
                    uint8_t t33 = gm_l5;
                    if (t33) {
                        void * t34 = gm_l0;
                        uint64_t t35 = gm_l4;
                        gm_f_recover_from_mjv4u61(t34, t35, ((uint8_t)1));
                    }
                    void * t36 = gm_l0;
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)t36) + 72));
                    uint64_t t38 = gm_l4;
                    uint8_t t39 = ((t37 == t38));
                    if (t39) {
                        void * t40 = gm_l0;
                        gm_tm4pc0emhrv1g t41;
                        gm_f_bump_q2i40re((void *)&t41, t40);
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
    }
    {
        void * t43 = gm_l0;
        gm_toh0ootodhjue t44 = gm_l3;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t43) + 128), t44);
    }
    goto gm_ls45;
gm_ld9_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t47 = gm_l0;
        gm_toh0ootodhjue t48 = gm_l3;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t47) + 128), t48);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls45:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_members_oq7gs8i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_closure a2) {
    struct gm_fr_members_oq7gs8i F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* what */
    gm_closure gm_l2; /* body */
    gm_toh0ootodhjue gm_l3; /* old */
    uint64_t gm_l4; /* before */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l5;
    gm_t9qkh0rsooc8d gm_l6;
    {
        void * t10 = gm_l0;
        gm_toh0ootodhjue t11;
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t11 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t11 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t12 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t10, GM_CONV(gm_cs3cuou245tr5f, t11)));
        gm_l3 = t12;
        {
            for (;;) {
                if (!((uint8_t)1)) {
                    goto gm_lb2;
                }
                {
                    void * t13 = gm_l0;
                    gm_t9qkh0rsooc8d t14;
                    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)67ULL));
                    uint8_t t15 = gm_f_eat_qmock9g(t13, t14);
                    if (t15) {
                        goto gm_lb2;
                    }
                    void * t16 = gm_l0;
                    uint8_t t17 = gm_f_at_eof_ebcpkv0(t16);
                    if (t17) {
                        void * t18 = gm_l0;
                        gm_b16_8 t19 = gm_l1;
                        gm_tnpifv20irnph t20;
                        GM_ST(gm_b16_8, ((uint8_t *)&t20 + 0), t19);
                        gm_b16_8 t21 = gm_f_format_iqcmufv_sso7d0d((void *)NULL, cx, NULL, t20);
                        if (gm_unw.kind) {
                            goto gm_ld9_1;
                        }
                        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
                        gm_b0_1 t23 = gm_f_expected_5famfb9_sso7d0d((void *)NULL, cx, NULL, t18, t22);
                        if (gm_unw.kind) {
                            goto gm_ld9_1;
                        }
                        goto gm_lb2;
                    }
                    void * t24 = gm_l0;
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 72));
                    gm_l4 = t25;
                    gm_closure t26 = gm_l2;
                    gm_closure t27 = t26;
                    gm_node *ccx28 = t27.cx;
                    gm_node cn29; { gm_node *f = gm_find(cx, 587034433); if (f) { cn29 = *f; cn29.next = ccx28; ccx28 = &cn29; } }
                    void * t30 = t27.code;
                    gm_t9qkh0rsooc8d t31;
                    if (GM_PTR_TAGGED(t30)) {
                        t31 = ((gm_t9qkh0rsooc8d (*)(void))GM_PTR_UNTAG(t30))();
                    } else {
                        t31 = ((gm_t9qkh0rsooc8d (*)(void *, gm_node *, gm_node *))t30)(t27.env, ccx28, NULL);
                    }
                    if (gm_unw.kind) {
                        goto gm_ld9_1;
                    }
                    gm_l6 = t31;
                    {
                        {
                            uint8_t t32 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                            if (t32) {
                                goto gm_lb6;
                            }
                            gm_l5 = ((uint8_t)1);
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            gm_l5 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 31, 12);
                    }
gm_lb5:;
                    uint8_t t33 = gm_l5;
                    if (t33) {
                        void * t34 = gm_l0;
                        uint64_t t35 = gm_l4;
                        gm_f_recover_from_mjv4u61(t34, t35, ((uint8_t)1));
                    }
                    void * t36 = gm_l0;
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)t36) + 72));
                    uint64_t t38 = gm_l4;
                    uint8_t t39 = ((t37 == t38));
                    if (t39) {
                        void * t40 = gm_l0;
                        gm_tm4pc0emhrv1g t41;
                        gm_f_bump_q2i40re((void *)&t41, t40);
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
    }
    {
        void * t43 = gm_l0;
        gm_toh0ootodhjue t44 = gm_l3;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t43) + 128), t44);
    }
    goto gm_ls45;
gm_ld9_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t47 = gm_l0;
        gm_toh0ootodhjue t48 = gm_l3;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t47) + 128), t48);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls45:;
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
__attribute__((aligned(4))) uint8_t gm_f_paren_has_colon_oeh66f1(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_paren_has_colon_oeh66f1 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* depth */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 170u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3fcbuehh3bs2 gm_l3;
    gm_l1 = ((uint64_t)0ULL);
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                uint64_t t20 = gm_l2;
                gm_f_nth_c0r2nvs((void *)&gm_l3, t19, t20);
                {
                    {
                        {
                            {
                                uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t22 = (uint8_t)(t21 == ((uint8_t)8ULL));
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                                uint8_t t24 = (uint8_t)(t23 == ((uint8_t)62ULL));
                                if (!t24) {
                                    goto gm_lb7;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t26 = (uint8_t)(t25 == ((uint8_t)8ULL));
                                if (!t26) {
                                    goto gm_lb8;
                                }
                                uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                                uint8_t t28 = (uint8_t)(t27 == ((uint8_t)64ULL));
                                if (!t28) {
                                    goto gm_lb8;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t30 = (uint8_t)(t29 == ((uint8_t)8ULL));
                                if (!t30) {
                                    goto gm_lb9;
                                }
                                uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                                uint8_t t32 = (uint8_t)(t31 == ((uint8_t)66ULL));
                                if (!t32) {
                                    goto gm_lb9;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        uint64_t t33 = gm_l1;
                        uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                        if (o35) gm_trap("integer overflow in `+`", gm_src8m8lg034q48k, 348, 74);
                        uint64_t t36 = r34;
                        gm_l1 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        {
                            {
                                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)8ULL));
                                if (!t38) {
                                    goto gm_lb12;
                                }
                                uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                                uint8_t t40 = (uint8_t)(t39 == ((uint8_t)63ULL));
                                if (!t40) {
                                    goto gm_lb12;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                            {
                                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)8ULL));
                                if (!t42) {
                                    goto gm_lb13;
                                }
                                uint8_t t43 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                                uint8_t t44 = (uint8_t)(t43 == ((uint8_t)65ULL));
                                if (!t44) {
                                    goto gm_lb13;
                                }
                                goto gm_lb11;
                            }
gm_lb13:;
                            {
                                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t46 = (uint8_t)(t45 == ((uint8_t)8ULL));
                                if (!t46) {
                                    goto gm_lb14;
                                }
                                uint8_t t47 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                                uint8_t t48 = (uint8_t)(t47 == ((uint8_t)67ULL));
                                if (!t48) {
                                    goto gm_lb14;
                                }
                                goto gm_lb11;
                            }
gm_lb14:;
                            goto gm_lb10;
                        }
gm_lb11:;
                        uint64_t t49 = gm_l1;
                        uint64_t x52 = t49;
                        uint64_t r50 = (uint64_t)(x52 - ((uint64_t)1ULL)); bool o51 = r50 > x52;
                        if (o51) gm_trap("integer overflow in `-`", gm_src8m8lg034q48k, 350, 17);
                        uint64_t t53 = r50;
                        gm_l1 = t53;
                        uint64_t t54 = gm_l1;
                        uint8_t t55 = ((t54 == ((uint64_t)0ULL)));
                        if (t55) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb10:;
                    {
                        uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                        uint8_t t57 = (uint8_t)(t56 == ((uint8_t)8ULL));
                        if (!t57) {
                            goto gm_lb15;
                        }
                        uint8_t t58 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                        uint8_t t59 = (uint8_t)(t58 == ((uint8_t)56ULL));
                        if (!t59) {
                            goto gm_lb15;
                        }
                        uint64_t t60 = gm_l1;
                        uint8_t t61 = ((t60 == ((uint64_t)1ULL)));
                        if (t61) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb15:;
                    {
                        uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                        uint8_t t63 = (uint8_t)(t62 == ((uint8_t)9ULL));
                        if (!t63) {
                            goto gm_lb16;
                        }
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
gm_lb16:;
                    {
                        goto gm_lb4;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 347, 9);
                }
gm_lb4:;
                uint64_t t64 = gm_l2;
                uint64_t r65; bool o66 = __builtin_add_overflow(t64, ((uint64_t)1ULL), &r65);
                if (o66) gm_trap("integer overflow in `+`", gm_src8m8lg034q48k, 357, 9);
                uint64_t t67 = r65;
                gm_l2 = t67;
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
inline __attribute__((aligned(4))) uint8_t gm_f_paren_is_param_list_0bbahvv(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_paren_is_param_list_0bbahvv F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 314u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint8_t gm_l3;
    void * t5 = gm_l0;
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)63ULL));
    uint8_t t7 = gm_f_nth_is_3fgqmcb(t5, ((uint64_t)1ULL), t6);
    if (t7) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    gm_l1 = ((uint64_t)1ULL);
    {
        for (;;) {
            void * t8 = gm_l0;
            uint64_t t9 = gm_l1;
            uint8_t t10 = gm_f_nth_is_name_oqhoobd(t8, t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                uint64_t t11 = gm_l1;
                uint64_t r12; bool o13 = __builtin_add_overflow(t11, ((uint64_t)1ULL), &r12);
                if (o13) gm_trap("integer overflow in `+`", gm_src8m8lg034q48k, 115, 9);
                uint64_t t14 = r12;
                gm_l1 = t14;
                void * t15 = gm_l0;
                uint64_t t16 = gm_l1;
                gm_t9qkh0rsooc8d t17;
                GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)57ULL));
                uint8_t t18 = gm_f_nth_is_3fgqmcb(t15, t16, t17);
                if (t18) {
                    void * t19 = gm_l0;
                    uint64_t t20 = gm_l1;
                    uint64_t r21; bool o22 = __builtin_add_overflow(t20, ((uint64_t)1ULL), &r21);
                    if (o22) gm_trap("integer overflow in `+`", gm_src8m8lg034q48k, 116, 55);
                    uint64_t t23 = r21;
                    uint8_t t24 = gm_f_nth_is_name_oqhoobd(t19, t23);
                    gm_l2 = t24;
                } else {
                    gm_l2 = ((uint8_t)0);
                }
                uint8_t t25 = gm_l2;
                uint8_t t26 = (uint8_t)!t25;
                if (t26) {
                    goto gm_lb1;
                }
                uint64_t t27 = gm_l1;
                uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
                if (o29) gm_trap("integer overflow in `+`", gm_src8m8lg034q48k, 117, 9);
                uint64_t t30 = r28;
                gm_l1 = t30;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t31 = gm_l1;
    uint8_t t32 = (t31 > ((uint64_t)1ULL));
    if (t32) {
        void * t33 = gm_l0;
        uint64_t t34 = gm_l1;
        gm_t3fcbuehh3bs2 t35;
        gm_f_nth_c0r2nvs((void *)&t35, t33, t34);
        gm_t9qkh0rsooc8d t36;
        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)56ULL));
        gm_t9qkh0rsooc8d t37;
        GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)54ULL));
        gm_t3fcbuehh3bs2 t38;
        GM_ST(uint8_t, (uint8_t *)&t38 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t38 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t38 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t38 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t38 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t38 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t38 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t38 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t38 + 8), t36);
        gm_t3fcbuehh3bs2 t39;
        GM_ST(uint8_t, (uint8_t *)&t39 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t39 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t39 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t39 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t39 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t39 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t39 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t39 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t39 + 8), t37);
        gm_t23tohc57ebhi t40;
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t40 + 0), t38);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t40 + 32), t39);
        uint8_t t41 = 0;
        if (gm_eqt7ftn1841u(((uint8_t *)&t40) + 0, ((uint8_t *)&t35))) t41 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t40) + 32, ((uint8_t *)&t35))) t41 = 1;
        uint8_t t42 = (uint8_t)(t41);
        gm_l3 = t42;
    } else {
        gm_l3 = ((uint8_t)0);
    }
    uint8_t t43 = gm_l3;
    F.ret = t43;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_parse_clause_cqi8t7k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_clause_cqi8t7k F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_t08olq97rscn3 gm_l2; /* name */
    uint8_t gm_l4; /* block_like */
    GM_STACK_CHECK(&F, 822u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4jn8fl3lmk5k gm_l6;
    gm_t0u0j6voh3loe gm_l7;
    gm_t4jn8fl3lmk5k gm_l8;
    gm_t0u0j6voh3loe gm_l9;
    gm_t0u0j6voh3loe gm_l10;
    gm_t5asan7c3lidi gm_l11;
    void * t5 = gm_l0;
    uint32_t t6 = gm_f_lo_fp82gt4(t5);
    gm_l1 = t6;
    {
        void * t7 = gm_l0;
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_svtkcim3vundp));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(17));
        gm_f_parse_decl_ident_31rb1id((void *)&gm_l6, (void *)NULL, cx, NULL, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t9) {
    } else {
        memset(&(*(gm_td118bo862g2q *)gm_out), 0, sizeof (*(gm_td118bo862g2q *)gm_out));
        ((uint8_t *)&(*(gm_td118bo862g2q *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_td118bo862g2q *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)&gm_l6) + 8), 32);
    }
    void * t10 = gm_l0;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_saf3o40admn10));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(24));
    gm_t9qkh0rsooc8d t12;
    GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)62ULL));
    gm_t0u0j6voh3loe t13 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t10, t12, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t13;
    uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t14) {
    } else {
        memset(&(*(gm_td118bo862g2q *)gm_out), 0, sizeof (*(gm_td118bo862g2q *)gm_out));
        ((uint8_t *)&(*(gm_td118bo862g2q *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_td118bo862g2q *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 4));
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_mho6jfm((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t16;
    }
    {
        for (;;) {
            void * t17 = gm_l0;
            gm_t9qkh0rsooc8d t18;
            GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)63ULL));
            uint8_t t19 = gm_f_at_54906rm(t17, t18);
            uint8_t t20 = (uint8_t)!t19;
            if (!t20) {
                goto gm_lb1;
            }
            {
                {
                    void * t21 = (void *)((uint8_t *)&F.l3);
                    void * t22 = gm_l0;
                    gm_b16_8 t23;
                    GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sri0h4dm5d3ul));
                    GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(16));
                    gm_f_parse_name_figjvbe((void *)&gm_l8, (void *)NULL, cx, NULL, t22, t23);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t24 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                    if (t24) {
                    } else {
                        memset(&(*(gm_td118bo862g2q *)gm_out), 0, sizeof (*(gm_td118bo862g2q *)gm_out));
                        ((uint8_t *)&(*(gm_td118bo862g2q *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_td118bo862g2q *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b0_1 t25 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t21, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l8) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t26 = gm_l0;
                gm_t9qkh0rsooc8d t27;
                GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)57ULL));
                uint8_t t28 = gm_f_eat_qmock9g(t26, t27);
                uint8_t t29 = (uint8_t)!t28;
                if (t29) {
                    goto gm_lb1;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t30 = gm_l0;
    gm_b16_8 t31;
    GM_ST(void *, (uint8_t *)&t31, (void *)(gm_sl34v6fvasecs));
    GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(30));
    gm_t9qkh0rsooc8d t32;
    GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)63ULL));
    gm_t0u0j6voh3loe t33 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t30, t32, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t33;
    uint8_t t34 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t34) {
    } else {
        memset(&(*(gm_td118bo862g2q *)gm_out), 0, sizeof (*(gm_td118bo862g2q *)gm_out));
        ((uint8_t *)&(*(gm_td118bo862g2q *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_td118bo862g2q *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t35 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l9) + 4));
    void * t36 = gm_l0;
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s5om28rj8ddf9));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(27));
    gm_t9qkh0rsooc8d t38;
    GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)60ULL));
    gm_t0u0j6voh3loe t39 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t36, t38, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t39;
    uint8_t t40 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t40) {
    } else {
        memset(&(*(gm_td118bo862g2q *)gm_out), 0, sizeof (*(gm_td118bo862g2q *)gm_out));
        ((uint8_t *)&(*(gm_td118bo862g2q *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_td118bo862g2q *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t41 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l10) + 4));
    void * t42 = gm_l0;
    uint8_t t43 = gm_f_starts_block_like_8e0988t(t42);
    gm_l4 = t43;
    {
        void * t44 = gm_l0;
        gm_f_parse_seq_expr_6up60aa((void *)&gm_l11, (void *)NULL, cx, NULL, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t45 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t45) {
    } else {
        memset(&(*(gm_td118bo862g2q *)gm_out), 0, sizeof (*(gm_td118bo862g2q *)gm_out));
        ((uint8_t *)&(*(gm_td118bo862g2q *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_td118bo862g2q *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l11) + 8), 96);
    }
    {
        gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_t08olq97rscn3 t47 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l2));
        void * t48 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t49 = gm_l0;
        uint32_t t50 = gm_l1;
        gm_tl874t2atnlh3 t51 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t49, t50));
        gm_t99vmhfllumbh t52;
        GM_ST(uint32_t, (uint8_t *)&t52 + 68, 0);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t52 + 0), t47);
        GM_ST(gm_b16_8, ((uint8_t *)&t52 + 32), t46);
        GM_ST(void *, ((uint8_t *)&t52 + 48), t48);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t52 + 56), t51);
        uint8_t t53 = gm_l4;
        gm_tb4hkl1mgr4f8 t54;
        GM_ST(uint8_t, (uint8_t *)&t54 + 73, 0);
        GM_ST(uint16_t, (uint8_t *)&t54 + 74, 0);
        GM_ST(uint32_t, (uint8_t *)&t54 + 76, 0);
        GM_ST(gm_t99vmhfllumbh, ((uint8_t *)&t54 + 0), t52);
        GM_ST(uint8_t, ((uint8_t *)&t54 + 72), t53);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_td118bo862g2q *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_td118bo862g2q *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_td118bo862g2q *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_td118bo862g2q *)gm_out))[0] = 0;
        GM_ST(gm_tb4hkl1mgr4f8, ((uint8_t *)&(*(gm_td118bo862g2q *)gm_out) + 8), t54);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_parse_clauses_2n3uc9a(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_parse_clauses_2n3uc9a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_parse_decl_params_ftnplpo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_decl_params_ftnplpo F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* params */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 375u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t0u0j6voh3loe gm_l5;
    gm_thk954m1ol1ig gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    void * t10 = gm_l0;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(0));
    gm_t9qkh0rsooc8d t12;
    GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)62ULL));
    gm_t0u0j6voh3loe t13 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t10, t12, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t13;
    uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t14) {
    } else {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 4));
    {
        void * t16 = gm_l0;
        gm_f_parse_params_3g43t5f((void *)&gm_l6, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t17) {
    } else {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l6) + 8), 24);
    }
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
    gm_l1 = t18;
    gm_b16_8 t19 = gm_l1;
    gm_l2 = t19;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l3;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t25 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t23) + (uintptr_t)t25 * 56), 56);
                        uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 16));
                        if (t26) {
                            void * t27 = gm_l0;
                            gm_tl874t2atnlh3 t28 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 40));
                            gm_b16_8 t29;
                            GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sarnmielr3qeu));
                            GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(82));
                            gm_b0_1 t30 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t27, t28, t29);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                            uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
                            if (t32) {
                                gm_l8 = ((uint8_t)1);
                            } else {
                                {
                                    {
                                        uint8_t t33 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l4) + 24)) != 0);
                                        if (t33) {
                                            goto gm_lb7;
                                        }
                                        gm_l9 = ((uint8_t)1);
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    {
                                        gm_l9 = ((uint8_t)0);
                                        goto gm_lb6;
                                    }
gm_lb8:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 12, 43);
                                }
gm_lb6:;
                                uint8_t t34 = gm_l9;
                                gm_l8 = t34;
                            }
                            uint8_t t35 = gm_l8;
                            if (t35) {
                                void * t36 = gm_l0;
                                gm_tl874t2atnlh3 t37 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 40));
                                gm_b16_8 t38;
                                GM_ST(void *, (uint8_t *)&t38, (void *)(gm_saab9e9ochkfq));
                                GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(55));
                                gm_b0_1 t39 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t36, t37, t38);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 9, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l3;
            uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t41;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t42 = gm_l1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), t42);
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
inline __attribute__((aligned(4))) void gm_f_parse_decl_params_ftnplpo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_decl_params_ftnplpo F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* params */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 375u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t0u0j6voh3loe gm_l5;
    gm_thk954m1ol1ig gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    void * t10 = gm_l0;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(0));
    gm_t9qkh0rsooc8d t12;
    GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)62ULL));
    gm_t0u0j6voh3loe t13 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t10, t12, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t13;
    uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t14) {
    } else {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 4));
    {
        void * t16 = gm_l0;
        gm_f_parse_params_3g43t5f_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t17) {
    } else {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l6) + 8), 24);
    }
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
    gm_l1 = t18;
    gm_b16_8 t19 = gm_l1;
    gm_l2 = t19;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l3;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t25 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t23) + (uintptr_t)t25 * 56), 56);
                        uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 16));
                        if (t26) {
                            void * t27 = gm_l0;
                            gm_tl874t2atnlh3 t28 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 40));
                            gm_b16_8 t29;
                            GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sarnmielr3qeu));
                            GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(82));
                            gm_b0_1 t30 = gm_f_report_djvi2hf_sso7d0d((void *)NULL, cx, NULL, t27, t28, t29);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                            uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
                            if (t32) {
                                gm_l8 = ((uint8_t)1);
                            } else {
                                {
                                    {
                                        uint8_t t33 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l4) + 24)) != 0);
                                        if (t33) {
                                            goto gm_lb7;
                                        }
                                        gm_l9 = ((uint8_t)1);
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    {
                                        gm_l9 = ((uint8_t)0);
                                        goto gm_lb6;
                                    }
gm_lb8:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 12, 43);
                                }
gm_lb6:;
                                uint8_t t34 = gm_l9;
                                gm_l8 = t34;
                            }
                            uint8_t t35 = gm_l8;
                            if (t35) {
                                void * t36 = gm_l0;
                                gm_tl874t2atnlh3 t37 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 40));
                                gm_b16_8 t38;
                                GM_ST(void *, (uint8_t *)&t38, (void *)(gm_saab9e9ochkfq));
                                GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(55));
                                gm_b0_1 t39 = gm_f_report_djvi2hf_sso7d0d((void *)NULL, cx, NULL, t36, t37, t38);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 9, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l3;
            uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t41;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t42 = gm_l1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tt7ek1a8bopcl *)gm_out) + 8), t42);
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
inline __attribute__((aligned(4))) void gm_f_parse_effect_lit_cqei081(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_effect_lit_cqei081 F;
    uint32_t gm_l1; /* start */
    gm_th2lqbo77pvsc gm_l2; /* params */
    gm_tl874t2atnlh3 gm_l4; /* whole */
    GM_STACK_CHECK(&F, 680u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_t9qkh0rsooc8d gm_l5;
    gm_tt7ek1a8bopcl gm_l6;
    gm_t0u0j6voh3loe gm_l7;
    void * t2 = F.l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_saqb7i299utsd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_t9qkh0rsooc8d t4 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t5) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t6 = F.l0;
    uint32_t t7 = gm_f_lo_fp82gt4(t6);
    gm_l1 = t7;
    {
        void * t8 = F.l0;
        gm_tm4pc0emhrv1g t9;
        gm_f_bump_q2i40re((void *)&t9, t8);
    }
    {
        memset(&gm_l2, 0, sizeof gm_l2);
    }
    void * t10 = F.l0;
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)62ULL));
    uint8_t t12 = gm_f_at_54906rm(t10, t11);
    if (t12) {
        {
            void * t13 = F.l0;
            gm_f_parse_decl_params_ftnplpo((void *)&gm_l6, (void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t14) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 8));
            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t15);
            ((uint8_t *)&gm_l2)[16] = 1;
        }
    }
    void * t16 = F.l0;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_s244ts3klchej));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(24));
    gm_t9qkh0rsooc8d t18;
    GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t19 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t16, t18, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t19;
    uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t20) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 4));
    {
        gm_trqfvmjtt4sij t22;
        gm_f_list_89j9i66((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t22;
    }
    void * t23 = F.l0;
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sbsjrunf4id25));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(11));
    gm_closure t25 = ((gm_closure){(void *)gm_f_fn_5uu3m89, (void *)&F.h, cx});
    gm_b0_1 t26 = gm_f_members_oq7gs8i((void *)NULL, cx, NULL, t23, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t27 = F.l0;
    uint32_t t28 = gm_l1;
    gm_tl874t2atnlh3 t29 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t27, t28));
    gm_l4 = t29;
    {
        void * t30 = F.l0;
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t32 = gm_l4;
        gm_th2lqbo77pvsc t33 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l2));
        gm_th0lu7is1il78 t34;
        GM_ST(uint32_t, (uint8_t *)&t34 + 52, 0);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t34 + 0), t33);
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 24), t31);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t34 + 40), t32);
        void * t35 = gm_f_new_jrcm1co((void *)NULL, cx, NULL, &t34, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_khrsvrpqlfg)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t36 = gm_l4;
        gm_tgred596vnmpr t37;
        memset(&t37, 0, sizeof t37);
        GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)33ULL));
        GM_ST(void *, ((uint8_t *)&t37 + 8), t35);
        gm_t5si4verbkncp t38;
        gm_f_mk_expr_53qj7nd((void *)&t38, t30, &t37, GM_CONV(gm_cseahvg8v7p0vs, t36));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t38);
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
inline __attribute__((aligned(4))) void gm_f_parse_effect_lit_cqei081_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_effect_lit_cqei081 F;
    uint32_t gm_l1; /* start */
    gm_th2lqbo77pvsc gm_l2; /* params */
    gm_tl874t2atnlh3 gm_l4; /* whole */
    GM_STACK_CHECK(&F, 680u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_t9qkh0rsooc8d gm_l5;
    gm_tt7ek1a8bopcl gm_l6;
    gm_t0u0j6voh3loe gm_l7;
    void * t2 = F.l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_saqb7i299utsd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_t9qkh0rsooc8d t4 = gm_f_deny_in_head_06d9o22_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t5) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t6 = F.l0;
    uint32_t t7 = gm_f_lo_fp82gt4(t6);
    gm_l1 = t7;
    {
        void * t8 = F.l0;
        gm_tm4pc0emhrv1g t9;
        gm_f_bump_q2i40re((void *)&t9, t8);
    }
    {
        memset(&gm_l2, 0, sizeof gm_l2);
    }
    void * t10 = F.l0;
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)62ULL));
    uint8_t t12 = gm_f_at_54906rm(t10, t11);
    if (t12) {
        {
            void * t13 = F.l0;
            gm_f_parse_decl_params_ftnplpo_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t14) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 8));
            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t15);
            ((uint8_t *)&gm_l2)[16] = 1;
        }
    }
    void * t16 = F.l0;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_s244ts3klchej));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(24));
    gm_t9qkh0rsooc8d t18;
    GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t19 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t16, t18, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t19;
    uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t20) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 4));
    {
        gm_trqfvmjtt4sij t22;
        gm_f_list_89j9i66_sso7d0d((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t22;
    }
    void * t23 = F.l0;
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sbsjrunf4id25));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(11));
    gm_closure t25 = ((gm_closure){(void *)gm_f_fn_5uu3m89, (void *)&F.h, cx});
    gm_b0_1 t26 = gm_f_members_oq7gs8i_sso7d0d((void *)NULL, cx, NULL, t23, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t27 = F.l0;
    uint32_t t28 = gm_l1;
    gm_tl874t2atnlh3 t29 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t27, t28));
    gm_l4 = t29;
    {
        void * t30 = F.l0;
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t32 = gm_l4;
        gm_th2lqbo77pvsc t33 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l2));
        gm_th0lu7is1il78 t34;
        GM_ST(uint32_t, (uint8_t *)&t34 + 52, 0);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t34 + 0), t33);
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 24), t31);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t34 + 40), t32);
        void * t35 = gm_f_new_jrcm1co_sso7d0d((void *)NULL, cx, NULL, &t34, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_khrsvrpqlfg)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t36 = gm_l4;
        gm_tgred596vnmpr t37;
        memset(&t37, 0, sizeof t37);
        GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)33ULL));
        GM_ST(void *, ((uint8_t *)&t37 + 8), t35);
        gm_t5si4verbkncp t38;
        gm_f_mk_expr_53qj7nd((void *)&t38, t30, &t37, GM_CONV(gm_cseahvg8v7p0vs, t36));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t38);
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
inline __attribute__((aligned(4))) void gm_f_parse_effect_ref_8cmc20n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_effect_ref_8cmc20n F;
    void * gm_l0; /* p */
    gm_toh0ootodhjue gm_l1; /* old */
    GM_STACK_CHECK(&F, 159u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l2;
    {
        void * t4 = gm_l0;
        gm_toh0ootodhjue t5;
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)1));
        GM_ST(uint8_t, ((uint8_t *)&t5 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t5 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t6 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t4, GM_CONV(gm_cs3cuou245tr5f, t5)));
        gm_l1 = t6;
        void * t7 = gm_l0;
        gm_f_parse_postfix_ao4kstr((void *)&gm_l2, (void *)NULL, cx, NULL, t7, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
    }
    {
        void * t9 = gm_l0;
        gm_toh0ootodhjue t10 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t9) + 128), t10);
    }
    goto gm_ls11;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t13 = gm_l0;
        gm_toh0ootodhjue t14 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t13) + 128), t14);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls11:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 104);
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
inline __attribute__((aligned(4))) void gm_f_parse_effect_ref_8cmc20n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_effect_ref_8cmc20n F;
    void * gm_l0; /* p */
    gm_toh0ootodhjue gm_l1; /* old */
    GM_STACK_CHECK(&F, 159u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l2;
    {
        void * t4 = gm_l0;
        gm_toh0ootodhjue t5;
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)1));
        GM_ST(uint8_t, ((uint8_t *)&t5 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t5 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t6 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t4, GM_CONV(gm_cs3cuou245tr5f, t5)));
        gm_l1 = t6;
        void * t7 = gm_l0;
        gm_f_parse_postfix_ao4kstr_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t7, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
    }
    {
        void * t9 = gm_l0;
        gm_toh0ootodhjue t10 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t9) + 128), t10);
    }
    goto gm_ls11;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t13 = gm_l0;
        gm_toh0ootodhjue t14 = gm_l1;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t13) + 128), t14);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls11:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 104);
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
inline __attribute__((aligned(4))) void gm_f_parse_enum_lit_mkbb9c6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_enum_lit_mkbb9c6 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_th2lqbo77pvsc gm_l2; /* params */
    void * gm_l3; /* tag_type */
    gm_b16_8 gm_l4; /* where_ */
    gm_b16_8 gm_l5; /* ms */
    gm_tl874t2atnlh3 gm_l6; /* whole */
    GM_STACK_CHECK(&F, 931u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l7;
    gm_tt7ek1a8bopcl gm_l8;
    gm_t5asan7c3lidi gm_l9;
    gm_tt7ek1a8bopcl gm_l10;
    gm_t0u0j6voh3loe gm_l11;
    void * t6 = gm_l0;
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(gm_s97q11qpdjac4));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(15));
    gm_t9qkh0rsooc8d t8 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t8;
    uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t9) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t10 = gm_l0;
    uint32_t t11 = gm_f_lo_fp82gt4(t10);
    gm_l1 = t11;
    {
        void * t12 = gm_l0;
        gm_tm4pc0emhrv1g t13;
        gm_f_bump_q2i40re((void *)&t13, t12);
    }
    {
        memset(&gm_l2, 0, sizeof gm_l2);
    }
    {
        {
            void * t14 = gm_l0;
            gm_t9qkh0rsooc8d t15;
            GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)62ULL));
            uint8_t t16 = gm_f_at_54906rm(t14, t15);
            if (!t16) {
                goto gm_lb2;
            }
            void * t17 = gm_l0;
            uint8_t t18 = gm_f_paren_is_param_list_0bbahvv(t17);
            if (!t18) {
                goto gm_lb2;
            }
            {
                void * t19 = gm_l0;
                gm_f_parse_decl_params_ftnplpo((void *)&gm_l8, (void *)NULL, cx, NULL, t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
            if (t20) {
            } else {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t21);
                ((uint8_t *)&gm_l2)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_l3 = ((void *)0);
    {
        {
            void * t22 = gm_l0;
            gm_t9qkh0rsooc8d t23;
            GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)66ULL));
            uint8_t t24 = gm_f_at_54906rm(t22, t23);
            uint8_t t25 = (uint8_t)!t24;
            if (!t25) {
                goto gm_lb4;
            }
            void * t26 = gm_l0;
            gm_b16_8 t27;
            GM_ST(void *, (uint8_t *)&t27, (void *)(gm_smglbbtmdmip2));
            GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(5));
            uint8_t t28 = gm_f_at_word_18dnh5f(t26, t27);
            uint8_t t29 = (uint8_t)!t28;
            if (!t29) {
                goto gm_lb4;
            }
            {
                void * t30 = gm_l0;
                gm_toh0ootodhjue t31;
                GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)1));
                GM_ST(uint8_t, ((uint8_t *)&t31 + 1), ((uint8_t)0));
                GM_ST(uint8_t, ((uint8_t *)&t31 + 2), ((uint8_t)0));
                gm_f_parse_type_in_bvi7uav((void *)&gm_l9, (void *)NULL, cx, NULL, t30, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t32 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
            if (t32) {
            } else {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                void * t33 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l9) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l3 = t33;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        void * t34 = gm_l0;
        gm_f_parse_where_opt_a5p2ja6((void *)&gm_l10, (void *)NULL, cx, NULL, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t35 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t35) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
    gm_l4 = t36;
    void * t37 = gm_l0;
    gm_b16_8 t38;
    GM_ST(void *, (uint8_t *)&t38, (void *)(gm_sil55316v69r8));
    GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(22));
    gm_t9qkh0rsooc8d t39;
    GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t40 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t37, t39, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t40;
    uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t41) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l11) + 4));
    void * t43 = gm_l0;
    gm_b16_8 t44 = gm_f_parse_enum_members_ghjk74u((void *)NULL, cx, NULL, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t44;
    void * t45 = gm_l0;
    uint32_t t46 = gm_l1;
    gm_tl874t2atnlh3 t47 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t45, t46));
    gm_l6 = t47;
    {
        void * t48 = gm_l0;
        void * t49 = gm_l3;
        gm_b16_8 t50 = gm_l4;
        gm_b16_8 t51 = gm_l5;
        gm_tl874t2atnlh3 t52 = gm_l6;
        gm_th2lqbo77pvsc t53 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l2));
        gm_tg8732ngbnf0p t54;
        GM_ST(uint32_t, (uint8_t *)&t54 + 76, 0);
        GM_ST(void *, ((uint8_t *)&t54 + 0), t49);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t54 + 8), t53);
        GM_ST(gm_b16_8, ((uint8_t *)&t54 + 32), t50);
        GM_ST(gm_b16_8, ((uint8_t *)&t54 + 48), t51);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t54 + 64), t52);
        void * t55 = gm_f_new_jpqes5m((void *)NULL, cx, NULL, &t54, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k5mdrompu9b)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t56 = gm_l6;
        gm_tgred596vnmpr t57;
        memset(&t57, 0, sizeof t57);
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)32ULL));
        GM_ST(void *, ((uint8_t *)&t57 + 8), t55);
        gm_t5si4verbkncp t58;
        gm_f_mk_expr_53qj7nd((void *)&t58, t48, &t57, GM_CONV(gm_cseahvg8v7p0vs, t56));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t58);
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
inline __attribute__((aligned(4))) void gm_f_parse_enum_lit_mkbb9c6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_enum_lit_mkbb9c6 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_th2lqbo77pvsc gm_l2; /* params */
    void * gm_l3; /* tag_type */
    gm_b16_8 gm_l4; /* where_ */
    gm_b16_8 gm_l5; /* ms */
    gm_tl874t2atnlh3 gm_l6; /* whole */
    GM_STACK_CHECK(&F, 931u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l7;
    gm_tt7ek1a8bopcl gm_l8;
    gm_t5asan7c3lidi gm_l9;
    gm_tt7ek1a8bopcl gm_l10;
    gm_t0u0j6voh3loe gm_l11;
    void * t6 = gm_l0;
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(gm_s97q11qpdjac4));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(15));
    gm_t9qkh0rsooc8d t8 = gm_f_deny_in_head_06d9o22_sso7d0d((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t8;
    uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t9) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t10 = gm_l0;
    uint32_t t11 = gm_f_lo_fp82gt4(t10);
    gm_l1 = t11;
    {
        void * t12 = gm_l0;
        gm_tm4pc0emhrv1g t13;
        gm_f_bump_q2i40re((void *)&t13, t12);
    }
    {
        memset(&gm_l2, 0, sizeof gm_l2);
    }
    {
        {
            void * t14 = gm_l0;
            gm_t9qkh0rsooc8d t15;
            GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)62ULL));
            uint8_t t16 = gm_f_at_54906rm(t14, t15);
            if (!t16) {
                goto gm_lb2;
            }
            void * t17 = gm_l0;
            uint8_t t18 = gm_f_paren_is_param_list_0bbahvv(t17);
            if (!t18) {
                goto gm_lb2;
            }
            {
                void * t19 = gm_l0;
                gm_f_parse_decl_params_ftnplpo_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
            if (t20) {
            } else {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t21);
                ((uint8_t *)&gm_l2)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_l3 = ((void *)0);
    {
        {
            void * t22 = gm_l0;
            gm_t9qkh0rsooc8d t23;
            GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)66ULL));
            uint8_t t24 = gm_f_at_54906rm(t22, t23);
            uint8_t t25 = (uint8_t)!t24;
            if (!t25) {
                goto gm_lb4;
            }
            void * t26 = gm_l0;
            gm_b16_8 t27;
            GM_ST(void *, (uint8_t *)&t27, (void *)(gm_smglbbtmdmip2));
            GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(5));
            uint8_t t28 = gm_f_at_word_18dnh5f(t26, t27);
            uint8_t t29 = (uint8_t)!t28;
            if (!t29) {
                goto gm_lb4;
            }
            {
                void * t30 = gm_l0;
                gm_toh0ootodhjue t31;
                GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)1));
                GM_ST(uint8_t, ((uint8_t *)&t31 + 1), ((uint8_t)0));
                GM_ST(uint8_t, ((uint8_t *)&t31 + 2), ((uint8_t)0));
                gm_f_parse_type_in_bvi7uav_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t30, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t32 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
            if (t32) {
            } else {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                void * t33 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l9) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l3 = t33;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        void * t34 = gm_l0;
        gm_f_parse_where_opt_a5p2ja6_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t35 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t35) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
    gm_l4 = t36;
    void * t37 = gm_l0;
    gm_b16_8 t38;
    GM_ST(void *, (uint8_t *)&t38, (void *)(gm_sil55316v69r8));
    GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(22));
    gm_t9qkh0rsooc8d t39;
    GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t40 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t37, t39, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t40;
    uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t41) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l11) + 4));
    void * t43 = gm_l0;
    gm_b16_8 t44 = gm_f_parse_enum_members_ghjk74u_sso7d0d((void *)NULL, cx, NULL, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t44;
    void * t45 = gm_l0;
    uint32_t t46 = gm_l1;
    gm_tl874t2atnlh3 t47 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t45, t46));
    gm_l6 = t47;
    {
        void * t48 = gm_l0;
        void * t49 = gm_l3;
        gm_b16_8 t50 = gm_l4;
        gm_b16_8 t51 = gm_l5;
        gm_tl874t2atnlh3 t52 = gm_l6;
        gm_th2lqbo77pvsc t53 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l2));
        gm_tg8732ngbnf0p t54;
        GM_ST(uint32_t, (uint8_t *)&t54 + 76, 0);
        GM_ST(void *, ((uint8_t *)&t54 + 0), t49);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t54 + 8), t53);
        GM_ST(gm_b16_8, ((uint8_t *)&t54 + 32), t50);
        GM_ST(gm_b16_8, ((uint8_t *)&t54 + 48), t51);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t54 + 64), t52);
        void * t55 = gm_f_new_jpqes5m_sso7d0d((void *)NULL, cx, NULL, &t54, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k5mdrompu9b)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t56 = gm_l6;
        gm_tgred596vnmpr t57;
        memset(&t57, 0, sizeof t57);
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)32ULL));
        GM_ST(void *, ((uint8_t *)&t57 + 8), t55);
        gm_t5si4verbkncp t58;
        gm_f_mk_expr_53qj7nd((void *)&t58, t48, &t57, GM_CONV(gm_cseahvg8v7p0vs, t56));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t58);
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
__attribute__((aligned(4))) void gm_f_parse_enum_member_14c8lv3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_enum_member_14c8lv3 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l2; /* cond */
    gm_b16_8 gm_l3; /* then */
    gm_th2lqbo77pvsc gm_l4; /* else_ */
    void * gm_l5; /* ty */
    gm_t08olq97rscn3 gm_l6; /* name */
    void * gm_l7; /* payload */
    void * gm_l8; /* value */
    GM_STACK_CHECK(&F, 1459u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l9;
    gm_t0u0j6voh3loe gm_l10;
    gm_t0u0j6voh3loe gm_l11;
    gm_t5asan7c3lidi gm_l12;
    gm_t4jn8fl3lmk5k gm_l13;
    gm_t5asan7c3lidi gm_l14;
    gm_t5asan7c3lidi gm_l15;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    void * t4 = gm_l0;
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)29ULL));
    uint8_t t6 = gm_f_eat_kw_tvv0v3e(t4, t5);
    if (t6) {
        {
            void * t7 = gm_l0;
            gm_f_parse_head_expr_6sofdhn((void *)&gm_l9, (void *)NULL, cx, NULL, t7);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
        if (t8) {
        } else {
            memset(&(*(gm_tqkrpoda7f1eu *)gm_out), 0, sizeof (*(gm_tqkrpoda7f1eu *)gm_out));
            ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t9 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l9) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l2 = t9;
        }
        void * t10 = gm_l0;
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_se7h6nse0tc33));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(25));
        gm_t9qkh0rsooc8d t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)66ULL));
        gm_t0u0j6voh3loe t13 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t10, t12, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t13;
        uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
        if (t14) {
        } else {
            memset(&(*(gm_tqkrpoda7f1eu *)gm_out), 0, sizeof (*(gm_tqkrpoda7f1eu *)gm_out));
            ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l10) + 4));
        void * t16 = gm_l0;
        gm_b16_8 t17 = gm_f_parse_enum_members_ghjk74u((void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t17;
        {
            memset(&gm_l4, 0, sizeof gm_l4);
        }
        void * t18 = gm_l0;
        gm_t9qkh0rsooc8d t19;
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)6ULL));
        uint8_t t20 = gm_f_eat_kw_tvv0v3e(t18, t19);
        if (t20) {
            void * t21 = gm_l0;
            gm_b16_8 t22;
            GM_ST(void *, (uint8_t *)&t22, (void *)(gm_skusvrbuvvp37));
            GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(12));
            gm_t9qkh0rsooc8d t23;
            GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)66ULL));
            gm_t0u0j6voh3loe t24 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t21, t23, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t24;
            uint8_t t25 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
            if (t25) {
            } else {
                memset(&(*(gm_tqkrpoda7f1eu *)gm_out), 0, sizeof (*(gm_tqkrpoda7f1eu *)gm_out));
                ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l11) + 4));
            void * t27 = gm_l0;
            gm_b16_8 t28 = gm_f_parse_enum_members_ghjk74u((void *)NULL, cx, NULL, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l4), t28);
            ((uint8_t *)&gm_l4)[16] = 1;
        }
        {
            void * t29 = gm_l2;
            gm_b16_8 t30 = gm_l3;
            void * t31 = gm_l0;
            uint32_t t32 = gm_l1;
            gm_th2lqbo77pvsc t33 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l4));
            gm_tl874t2atnlh3 t34 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t31, t32));
            gm_t7bjbmukv26e7 t35;
            GM_ST(uint32_t, (uint8_t *)&t35 + 60, 0);
            GM_ST(void *, ((uint8_t *)&t35 + 0), t29);
            GM_ST(gm_b16_8, ((uint8_t *)&t35 + 8), t30);
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t35 + 24), t33);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t35 + 48), t34);
            gm_tnc9an6m64suj t36;
            GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t7bjbmukv26e7, ((uint8_t *)&t36 + 8), t35);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 0;
            GM_ST(gm_tnc9an6m64suj, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), t36);
            goto gm_fdone;
        }
    }
    void * t37 = gm_l0;
    gm_t9qkh0rsooc8d t38;
    GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)50ULL));
    uint8_t t39 = gm_f_eat_qmock9g(t37, t38);
    if (t39) {
        {
            void * t40 = gm_l0;
            gm_f_parse_type_2m93dtq((void *)&gm_l12, (void *)NULL, cx, NULL, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
        if (t41) {
        } else {
            memset(&(*(gm_tqkrpoda7f1eu *)gm_out), 0, sizeof (*(gm_tqkrpoda7f1eu *)gm_out));
            ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t42 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l12) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t42;
        }
        {
            void * t43 = gm_l5;
            void * t44 = gm_l0;
            uint32_t t45 = gm_l1;
            gm_tl874t2atnlh3 t46 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t44, t45));
            gm_t63o49kghhc9t t47;
            GM_ST(uint32_t, (uint8_t *)&t47 + 20, 0);
            GM_ST(void *, ((uint8_t *)&t47 + 0), t43);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t47 + 8), t46);
            gm_tnc9an6m64suj t48;
            memset(&t48, 0, sizeof t48);
            GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t63o49kghhc9t, ((uint8_t *)&t48 + 8), t47);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 0;
            GM_ST(gm_tnc9an6m64suj, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), t48);
            goto gm_fdone;
        }
    }
    {
        void * t49 = gm_l0;
        gm_b16_8 t50;
        GM_ST(void *, (uint8_t *)&t50, (void *)(gm_srk1d80eamfhd));
        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(14));
        gm_f_parse_decl_ident_31rb1id((void *)&gm_l13, (void *)NULL, cx, NULL, t49, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t51 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
    if (t51) {
    } else {
        memset(&(*(gm_tqkrpoda7f1eu *)gm_out), 0, sizeof (*(gm_tqkrpoda7f1eu *)gm_out));
        ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l6), (((uint8_t *)&gm_l13) + 8), 32);
    }
    gm_l7 = ((void *)0);
    void * t52 = gm_l0;
    gm_t9qkh0rsooc8d t53;
    GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)62ULL));
    uint8_t t54 = gm_f_at_54906rm(t52, t53);
    if (t54) {
        {
            void * t55 = gm_l0;
            gm_f_parse_payload_vjr72b5((void *)&gm_l14, (void *)NULL, cx, NULL, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t56 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
        if (t56) {
        } else {
            memset(&(*(gm_tqkrpoda7f1eu *)gm_out), 0, sizeof (*(gm_tqkrpoda7f1eu *)gm_out));
            ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t57 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l14) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t57;
        }
    }
    gm_l8 = ((void *)0);
    void * t58 = gm_l0;
    gm_t9qkh0rsooc8d t59;
    GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)22ULL));
    uint8_t t60 = gm_f_eat_qmock9g(t58, t59);
    if (t60) {
        {
            void * t61 = gm_l0;
            gm_f_parse_expr_bkb2n6e((void *)&gm_l15, (void *)NULL, cx, NULL, t61);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t62 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
        if (t62) {
        } else {
            memset(&(*(gm_tqkrpoda7f1eu *)gm_out), 0, sizeof (*(gm_tqkrpoda7f1eu *)gm_out));
            ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t63 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l15) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t63;
        }
    }
    {
        void * t64 = gm_l7;
        void * t65 = gm_l8;
        void * t66 = gm_l0;
        uint32_t t67 = gm_l1;
        gm_t08olq97rscn3 t68 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
        gm_tl874t2atnlh3 t69 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t66, t67));
        gm_tnljbma3s3h16 t70;
        GM_ST(uint32_t, (uint8_t *)&t70 + 60, 0);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t70 + 0), t68);
        GM_ST(void *, ((uint8_t *)&t70 + 32), t64);
        GM_ST(void *, ((uint8_t *)&t70 + 40), t65);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t70 + 48), t69);
        gm_tnc9an6m64suj t71;
        GM_ST(uint8_t, (uint8_t *)&t71 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t71 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tnljbma3s3h16, ((uint8_t *)&t71 + 8), t70);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 0;
        GM_ST(gm_tnc9an6m64suj, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), t71);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_parse_enum_members_ghjk74u(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_parse_enum_members_ghjk74u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_parse_foreign_l4091na(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_foreign_l4091na F;
    uint32_t gm_l1; /* start */
    gm_tibupt4dmcqai gm_l2; /* lib */
    gm_tl874t2atnlh3 gm_l4; /* whole */
    GM_STACK_CHECK(&F, 847u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_t9qkh0rsooc8d gm_l5;
    gm_t5asan7c3lidi gm_l6;
    gm_t3fcbuehh3bs2 gm_l7;
    gm_t0u0j6voh3loe gm_l8;
    void * t4 = F.l0;
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_scmbb8a9enevr));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(15));
    gm_t9qkh0rsooc8d t6 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t6;
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t8 = F.l0;
    uint32_t t9 = gm_f_lo_fp82gt4(t8);
    gm_l1 = t9;
    {
        void * t10 = F.l0;
        gm_tm4pc0emhrv1g t11;
        gm_f_bump_q2i40re((void *)&t11, t10);
    }
    {
        {
            {
                void * t12 = F.l0;
                gm_f_kind_k239kpg((void *)&gm_l7, t12);
            }
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)5ULL));
            if (!t14) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l2), (((uint8_t *)&gm_l7) + 8), 24);
            }
            {
                void * t15 = F.l0;
                gm_tm4pc0emhrv1g t16;
                gm_f_bump_q2i40re((void *)&t16, t15);
            }
            void * t17 = F.l0;
            gm_b16_8 t18;
            GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sfiqishktrbg2));
            GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(26));
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)66ULL));
            gm_t0u0j6voh3loe t20 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t17, t19, t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t20;
            uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
            if (t21) {
            } else {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_tl874t2atnlh3 t22 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 4));
            {
                gm_trqfvmjtt4sij t23;
                gm_f_list_ps4qcsk((void *)&t23, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t23;
            }
            void * t24 = F.l0;
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sa0amdcmvej1l));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(13));
            gm_closure t26 = ((gm_closure){(void *)gm_f_fn_k9gnssn, (void *)&F.h, cx});
            gm_b0_1 t27 = gm_f_members_oq7gs8i((void *)NULL, cx, NULL, t24, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t28 = F.l0;
            uint32_t t29 = gm_l1;
            gm_tl874t2atnlh3 t30 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t28, t29));
            gm_l4 = t30;
            {
                void * t31 = F.l0;
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                gm_tl874t2atnlh3 t33 = gm_l4;
                gm_tibupt4dmcqai t34 = GM_LD(gm_tibupt4dmcqai, ((uint8_t *)&gm_l2));
                gm_tjbbfnqt6296n t35;
                GM_ST(uint32_t, (uint8_t *)&t35 + 52, 0);
                GM_ST(gm_tibupt4dmcqai, ((uint8_t *)&t35 + 0), t34);
                GM_ST(gm_b16_8, ((uint8_t *)&t35 + 24), t32);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t35 + 40), t33);
                void * t36 = gm_f_new_asf83v8((void *)NULL, cx, NULL, &t35, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k1c23houpq5)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tl874t2atnlh3 t37 = gm_l4;
                gm_tgred596vnmpr t38;
                memset(&t38, 0, sizeof t38);
                GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)38ULL));
                GM_ST(void *, ((uint8_t *)&t38 + 8), t36);
                gm_t5si4verbkncp t39;
                gm_f_mk_expr_53qj7nd((void *)&t39, t31, &t38, GM_CONV(gm_cseahvg8v7p0vs, t37));
                GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
                ((uint8_t *)&gm_l6)[0] = 0;
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&gm_l6 + 8), t39);
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t40 = F.l0;
        gm_b16_8 t41;
        GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s9b8bk12k1acq));
        GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(52));
        gm_b0_1 t42 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t40, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
        gm_l6 = GM_ZERO(gm_t5asan7c3lidi);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l6), 104);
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
inline __attribute__((aligned(4))) void gm_f_parse_foreign_l4091na_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_foreign_l4091na F;
    uint32_t gm_l1; /* start */
    gm_tibupt4dmcqai gm_l2; /* lib */
    gm_tl874t2atnlh3 gm_l4; /* whole */
    GM_STACK_CHECK(&F, 847u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_t9qkh0rsooc8d gm_l5;
    gm_t5asan7c3lidi gm_l6;
    gm_t3fcbuehh3bs2 gm_l7;
    gm_t0u0j6voh3loe gm_l8;
    void * t4 = F.l0;
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_scmbb8a9enevr));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(15));
    gm_t9qkh0rsooc8d t6 = gm_f_deny_in_head_06d9o22_sso7d0d((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t6;
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t8 = F.l0;
    uint32_t t9 = gm_f_lo_fp82gt4(t8);
    gm_l1 = t9;
    {
        void * t10 = F.l0;
        gm_tm4pc0emhrv1g t11;
        gm_f_bump_q2i40re((void *)&t11, t10);
    }
    {
        {
            {
                void * t12 = F.l0;
                gm_f_kind_k239kpg((void *)&gm_l7, t12);
            }
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)5ULL));
            if (!t14) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l2), (((uint8_t *)&gm_l7) + 8), 24);
            }
            {
                void * t15 = F.l0;
                gm_tm4pc0emhrv1g t16;
                gm_f_bump_q2i40re((void *)&t16, t15);
            }
            void * t17 = F.l0;
            gm_b16_8 t18;
            GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sfiqishktrbg2));
            GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(26));
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)66ULL));
            gm_t0u0j6voh3loe t20 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t17, t19, t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t20;
            uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
            if (t21) {
            } else {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_tl874t2atnlh3 t22 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 4));
            {
                gm_trqfvmjtt4sij t23;
                gm_f_list_ps4qcsk_sso7d0d((void *)&t23, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t23;
            }
            void * t24 = F.l0;
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sa0amdcmvej1l));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(13));
            gm_closure t26 = ((gm_closure){(void *)gm_f_fn_k9gnssn, (void *)&F.h, cx});
            gm_b0_1 t27 = gm_f_members_oq7gs8i_sso7d0d((void *)NULL, cx, NULL, t24, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t28 = F.l0;
            uint32_t t29 = gm_l1;
            gm_tl874t2atnlh3 t30 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t28, t29));
            gm_l4 = t30;
            {
                void * t31 = F.l0;
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                gm_tl874t2atnlh3 t33 = gm_l4;
                gm_tibupt4dmcqai t34 = GM_LD(gm_tibupt4dmcqai, ((uint8_t *)&gm_l2));
                gm_tjbbfnqt6296n t35;
                GM_ST(uint32_t, (uint8_t *)&t35 + 52, 0);
                GM_ST(gm_tibupt4dmcqai, ((uint8_t *)&t35 + 0), t34);
                GM_ST(gm_b16_8, ((uint8_t *)&t35 + 24), t32);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t35 + 40), t33);
                void * t36 = gm_f_new_asf83v8_sso7d0d((void *)NULL, cx, NULL, &t35, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k1c23houpq5)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tl874t2atnlh3 t37 = gm_l4;
                gm_tgred596vnmpr t38;
                memset(&t38, 0, sizeof t38);
                GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)38ULL));
                GM_ST(void *, ((uint8_t *)&t38 + 8), t36);
                gm_t5si4verbkncp t39;
                gm_f_mk_expr_53qj7nd((void *)&t39, t31, &t38, GM_CONV(gm_cseahvg8v7p0vs, t37));
                GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
                ((uint8_t *)&gm_l6)[0] = 0;
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&gm_l6 + 8), t39);
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t40 = F.l0;
        gm_b16_8 t41;
        GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s9b8bk12k1acq));
        GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(52));
        gm_b0_1 t42 = gm_f_expected_5famfb9_sso7d0d((void *)NULL, cx, NULL, t40, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
        gm_l6 = GM_ZERO(gm_t5asan7c3lidi);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l6), 104);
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
__attribute__((aligned(4))) void gm_f_parse_foreign_member_rjqa59g(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_foreign_member_rjqa59g F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_b16_8 gm_l2; /* all */
    uint8_t gm_l4; /* global */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t08olq97rscn3 gm_l8; /* name */
    void * gm_l9; /* ty */
    gm_t08olq97rscn3 gm_l10; /* name */
    GM_STACK_CHECK(&F, 1738u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tt7ek1a8bopcl gm_l12;
    gm_t4jn8fl3lmk5k gm_l13;
    gm_t0u0j6voh3loe gm_l14;
    gm_t5asan7c3lidi gm_l15;
    gm_t4jn8fl3lmk5k gm_l16;
    gm_t0u0j6voh3loe gm_l17;
    gm_tdmdfjrg7d59n gm_l18;
    void * t9 = gm_l0;
    uint32_t t10 = gm_f_lo_fp82gt4(t9);
    gm_l1 = t10;
    {
        void * t11 = gm_l0;
        gm_f_parse_attrs_imvfdlq((void *)&gm_l12, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t12) {
    } else {
        memset(&(*(gm_tspns3qg8u35u *)gm_out), 0, sizeof (*(gm_tspns3qg8u35u *)gm_out));
        ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
    gm_l2 = t13;
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_18sm81j((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t14;
    }
    gm_l4 = ((uint8_t)0);
    gm_b16_8 t15 = gm_l2;
    gm_l5 = t15;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l6;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t21 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)t19) + (uintptr_t)t21 * 72), 72);
                        {
                            {
                                gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                gm_b16_8 t23;
                                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sptnm8c6c52dr));
                                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(6));
                                uint8_t t24 = (gm_eq0iqiubfm7e(((uint8_t *)&t22), ((uint8_t *)&t23)));
                                if (!t24) {
                                    goto gm_lb7;
                                }
                                uint8_t t25 = gm_l4;
                                uint8_t t26 = (uint8_t)!t25;
                                if (!t26) {
                                    goto gm_lb7;
                                }
                                gm_l4 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            void * t27 = (void *)((uint8_t *)&F.l3);
                            gm_b0_1 t28 = gm_f_push_9cfi95o((void *)NULL, cx, NULL, t27, &(*(gm_tkacitepg5fk0 *)((uint8_t *)&F.l7)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 241, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l6;
            uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t30;
        }
    }
gm_lb1:;
    uint8_t t31 = gm_l4;
    if (t31) {
        {
            void * t32 = gm_l0;
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(gm_semavgcmso3pp));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(32));
            gm_f_parse_decl_ident_31rb1id((void *)&gm_l13, (void *)NULL, cx, NULL, t32, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t34 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
        if (t34) {
        } else {
            memset(&(*(gm_tspns3qg8u35u *)gm_out), 0, sizeof (*(gm_tspns3qg8u35u *)gm_out));
            ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&gm_l8), (((uint8_t *)&gm_l13) + 8), 32);
        }
        void * t35 = gm_l0;
        gm_b16_8 t36;
        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_s3qnfqte7c8r2));
        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(34));
        gm_t9qkh0rsooc8d t37;
        GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)56ULL));
        gm_t0u0j6voh3loe t38 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t35, t37, t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = t38;
        uint8_t t39 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
        if (t39) {
        } else {
            memset(&(*(gm_tspns3qg8u35u *)gm_out), 0, sizeof (*(gm_tspns3qg8u35u *)gm_out));
            ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l14) + 4));
        {
            void * t41 = gm_l0;
            gm_f_parse_type_2m93dtq((void *)&gm_l15, (void *)NULL, cx, NULL, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t42 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
        if (t42) {
        } else {
            memset(&(*(gm_tspns3qg8u35u *)gm_out), 0, sizeof (*(gm_tspns3qg8u35u *)gm_out));
            ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t43 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l15) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t43;
        }
        {
            gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            void * t45 = gm_l9;
            gm_t08olq97rscn3 t46 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l8));
            gm_ts686ckv8ehm2 t47;
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t47 + 0), t46);
            GM_ST(void *, ((uint8_t *)&t47 + 32), t45);
            void * t48 = gm_l0;
            uint32_t t49 = gm_l1;
            gm_tg69e9d4krfe7 t50;
            memset(&t50, 0, sizeof t50);
            GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts686ckv8ehm2, ((uint8_t *)&t50 + 8), t47);
            gm_tl874t2atnlh3 t51 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t48, t49));
            gm_t7rh4gj19r55v t52;
            GM_ST(uint32_t, (uint8_t *)&t52 + 140, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t52 + 0), t44);
            GM_ST(gm_tg69e9d4krfe7, ((uint8_t *)&t52 + 16), t50);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t52 + 128), t51);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out))[0] = 0;
            GM_ST(gm_t7rh4gj19r55v, ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 8), t52);
            goto gm_fdone;
        }
    }
    {
        void * t53 = gm_l0;
        gm_b16_8 t54;
        GM_ST(void *, (uint8_t *)&t54, (void *)(gm_shhtc33mlfd4u));
        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(30));
        gm_f_parse_decl_ident_31rb1id((void *)&gm_l16, (void *)NULL, cx, NULL, t53, t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t55 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
    if (t55) {
    } else {
        memset(&(*(gm_tspns3qg8u35u *)gm_out), 0, sizeof (*(gm_tspns3qg8u35u *)gm_out));
        ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l10), (((uint8_t *)&gm_l16) + 8), 32);
    }
    void * t56 = gm_l0;
    gm_b16_8 t57;
    GM_ST(void *, (uint8_t *)&t57, (void *)(gm_s8l7qb8s3942u));
    GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(34));
    gm_t9qkh0rsooc8d t58;
    GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)54ULL));
    gm_t0u0j6voh3loe t59 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t56, t58, t57);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l17 = t59;
    uint8_t t60 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
    if (t60) {
    } else {
        memset(&(*(gm_tspns3qg8u35u *)gm_out), 0, sizeof (*(gm_tspns3qg8u35u *)gm_out));
        ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t61 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l17) + 4));
    void * t62 = gm_l0;
    gm_t9qkh0rsooc8d t63;
    GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)11ULL));
    uint8_t t64 = gm_f_at_kw_p0r3sr9(t62, t63);
    uint8_t t65 = (uint8_t)!t64;
    if (t65) {
        void * t66 = gm_l0;
        gm_b16_8 t67;
        GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sb3efvtufksie));
        GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(36));
        gm_b0_1 t68 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t66, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_tspns3qg8u35u *)gm_out), 0, sizeof (*(gm_tspns3qg8u35u *)gm_out));
        ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t69 = gm_l0;
        gm_f_parse_fn_type_sig_jrv5v82((void *)&gm_l18, (void *)NULL, cx, NULL, t69, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t70 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
    if (t70) {
    } else {
        memset(&(*(gm_tspns3qg8u35u *)gm_out), 0, sizeof (*(gm_tspns3qg8u35u *)gm_out));
        ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l18) + 8), 72);
    }
    {
        gm_b16_8 t71 = gm_l2;
        gm_t08olq97rscn3 t72 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l10));
        gm_tlivgedjs5ps3 t73 = GM_LD(gm_tlivgedjs5ps3, ((uint8_t *)&F.l11));
        gm_t70h2c775g4n7 t74;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t74 + 0), t72);
        GM_ST(gm_tlivgedjs5ps3, ((uint8_t *)&t74 + 32), t73);
        void * t75 = gm_l0;
        uint32_t t76 = gm_l1;
        gm_tg69e9d4krfe7 t77;
        GM_ST(uint8_t, (uint8_t *)&t77 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t77 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t77 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t70h2c775g4n7, ((uint8_t *)&t77 + 8), t74);
        gm_tl874t2atnlh3 t78 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t75, t76));
        gm_t7rh4gj19r55v t79;
        GM_ST(uint32_t, (uint8_t *)&t79 + 140, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t71);
        GM_ST(gm_tg69e9d4krfe7, ((uint8_t *)&t79 + 16), t77);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t79 + 128), t78);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out))[0] = 0;
        GM_ST(gm_t7rh4gj19r55v, ((uint8_t *)&(*(gm_tspns3qg8u35u *)gm_out) + 8), t79);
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
inline __attribute__((aligned(4))) void gm_f_parse_handler_lit_1nkojsu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_handler_lit_1nkojsu F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l2; /* effect_ */
    gm_b16_8 gm_l3; /* clauses */
    gm_tl874t2atnlh3 gm_l4; /* whole */
    GM_STACK_CHECK(&F, 654u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l5;
    gm_t5asan7c3lidi gm_l6;
    gm_t0u0j6voh3loe gm_l7;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snud2jia3fe8d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_t9qkh0rsooc8d t4 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t5) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t6 = gm_l0;
    uint32_t t7 = gm_f_lo_fp82gt4(t6);
    gm_l1 = t7;
    {
        void * t8 = gm_l0;
        gm_tm4pc0emhrv1g t9;
        gm_f_bump_q2i40re((void *)&t9, t8);
    }
    {
        void * t10 = gm_l0;
        gm_f_parse_effect_ref_8cmc20n((void *)&gm_l6, (void *)NULL, cx, NULL, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t11) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t12 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l6) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t12;
    }
    void * t13 = gm_l0;
    gm_b16_8 t14;
    GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sac45tip59t28));
    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(25));
    gm_t9qkh0rsooc8d t15;
    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t16 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t13, t15, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t16;
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t17) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t18 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 4));
    void * t19 = gm_l0;
    gm_b16_8 t20 = gm_f_parse_clauses_2n3uc9a((void *)NULL, cx, NULL, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t20;
    void * t21 = gm_l0;
    uint32_t t22 = gm_l1;
    gm_tl874t2atnlh3 t23 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t21, t22));
    gm_l4 = t23;
    {
        void * t24 = gm_l0;
        void * t25 = gm_l2;
        gm_b16_8 t26 = gm_l3;
        gm_tl874t2atnlh3 t27 = gm_l4;
        gm_tiacef8jroje2 t28;
        GM_ST(uint32_t, (uint8_t *)&t28 + 36, 0);
        GM_ST(void *, ((uint8_t *)&t28 + 0), t25);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 8), t26);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t28 + 24), t27);
        void * t29 = gm_f_new_ejgnaq4((void *)NULL, cx, NULL, &t28, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k4r4naur081)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t30 = gm_l4;
        gm_tgred596vnmpr t31;
        memset(&t31, 0, sizeof t31);
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)36ULL));
        GM_ST(void *, ((uint8_t *)&t31 + 8), t29);
        gm_t5si4verbkncp t32;
        gm_f_mk_expr_53qj7nd((void *)&t32, t24, &t31, GM_CONV(gm_cseahvg8v7p0vs, t30));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t32);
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
inline __attribute__((aligned(4))) void gm_f_parse_handler_lit_1nkojsu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_handler_lit_1nkojsu F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l2; /* effect_ */
    gm_b16_8 gm_l3; /* clauses */
    gm_tl874t2atnlh3 gm_l4; /* whole */
    GM_STACK_CHECK(&F, 654u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l5;
    gm_t5asan7c3lidi gm_l6;
    gm_t0u0j6voh3loe gm_l7;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_snud2jia3fe8d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_t9qkh0rsooc8d t4 = gm_f_deny_in_head_06d9o22_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t5) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t6 = gm_l0;
    uint32_t t7 = gm_f_lo_fp82gt4(t6);
    gm_l1 = t7;
    {
        void * t8 = gm_l0;
        gm_tm4pc0emhrv1g t9;
        gm_f_bump_q2i40re((void *)&t9, t8);
    }
    {
        void * t10 = gm_l0;
        gm_f_parse_effect_ref_8cmc20n_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t11) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t12 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l6) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t12;
    }
    void * t13 = gm_l0;
    gm_b16_8 t14;
    GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sac45tip59t28));
    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(25));
    gm_t9qkh0rsooc8d t15;
    GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t16 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t13, t15, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t16;
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t17) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t18 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 4));
    void * t19 = gm_l0;
    gm_b16_8 t20 = gm_f_parse_clauses_2n3uc9a_sso7d0d((void *)NULL, cx, NULL, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t20;
    void * t21 = gm_l0;
    uint32_t t22 = gm_l1;
    gm_tl874t2atnlh3 t23 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t21, t22));
    gm_l4 = t23;
    {
        void * t24 = gm_l0;
        void * t25 = gm_l2;
        gm_b16_8 t26 = gm_l3;
        gm_tl874t2atnlh3 t27 = gm_l4;
        gm_tiacef8jroje2 t28;
        GM_ST(uint32_t, (uint8_t *)&t28 + 36, 0);
        GM_ST(void *, ((uint8_t *)&t28 + 0), t25);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 8), t26);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t28 + 24), t27);
        void * t29 = gm_f_new_ejgnaq4_sso7d0d((void *)NULL, cx, NULL, &t28, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k4r4naur081)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t30 = gm_l4;
        gm_tgred596vnmpr t31;
        memset(&t31, 0, sizeof t31);
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)36ULL));
        GM_ST(void *, ((uint8_t *)&t31 + 8), t29);
        gm_t5si4verbkncp t32;
        gm_f_mk_expr_53qj7nd((void *)&t32, t24, &t31, GM_CONV(gm_cseahvg8v7p0vs, t30));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t32);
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
__attribute__((aligned(4))) void gm_f_parse_op_decl_681ptb5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_op_decl_681ptb5 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_t08olq97rscn3 gm_l2; /* name */
    gm_t9qkh0rsooc8d gm_l3; /* k */
    gm_b16_8 gm_l4; /* params */
    void * gm_l5; /* ret */
    void * gm_l6; /* default */
    GM_STACK_CHECK(&F, 949u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4jn8fl3lmk5k gm_l7;
    gm_t0u0j6voh3loe gm_l8;
    gm_t3fcbuehh3bs2 gm_l9;
    gm_t0u0j6voh3loe gm_l10;
    gm_thk954m1ol1ig gm_l11;
    gm_th2lqbo77pvsc gm_l12;
    gm_t5asan7c3lidi gm_l13;
    gm_t5asan7c3lidi gm_l14;
    void * t7 = gm_l0;
    uint32_t t8 = gm_f_lo_fp82gt4(t7);
    gm_l1 = t8;
    {
        void * t9 = gm_l0;
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_svtkcim3vundp));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(17));
        gm_f_parse_decl_ident_31rb1id((void *)&gm_l7, (void *)NULL, cx, NULL, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t11) {
    } else {
        memset(&(*(gm_tc8nsbqg6knif *)gm_out), 0, sizeof (*(gm_tc8nsbqg6knif *)gm_out));
        ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)&gm_l7) + 8), 32);
    }
    void * t12 = gm_l0;
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s2jg45h85jjgj));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(36));
    gm_t9qkh0rsooc8d t14;
    GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)56ULL));
    gm_t0u0j6voh3loe t15 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t12, t14, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t15;
    uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t16) {
    } else {
        memset(&(*(gm_tc8nsbqg6knif *)gm_out), 0, sizeof (*(gm_tc8nsbqg6knif *)gm_out));
        ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t17 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 4));
    {
        void * t18 = gm_l0;
        gm_f_kind_k239kpg((void *)&gm_l9, t18);
    }
    {
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)2ULL));
            if (!t20) {
                goto gm_lb2;
            }
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)&gm_l9) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)11ULL));
            if (!t22) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t23;
            GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)0ULL));
            gm_l3 = t23;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)2ULL));
            if (!t25) {
                goto gm_lb3;
            }
            uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)&gm_l9) + 8) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)9ULL));
            if (!t27) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t28;
            GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)1ULL));
            gm_l3 = t28;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)2ULL));
            if (!t30) {
                goto gm_lb4;
            }
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)&gm_l9) + 8) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)3ULL));
            if (!t32) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t33;
            GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)2ULL));
            gm_l3 = t33;
            goto gm_lb1;
        }
gm_lb4:;
        {
            void * t34 = gm_l0;
            gm_b16_8 t35;
            GM_ST(void *, (uint8_t *)&t35, (void *)(gm_se84lb2ddmuai));
            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(20));
            gm_b0_1 t36 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t34, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            memset(&(*(gm_tc8nsbqg6knif *)gm_out), 0, sizeof (*(gm_tc8nsbqg6knif *)gm_out));
            ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 146, 10);
    }
gm_lb1:;
    {
        void * t37 = gm_l0;
        gm_tm4pc0emhrv1g t38;
        gm_f_bump_q2i40re((void *)&t38, t37);
    }
    void * t39 = gm_l0;
    gm_b16_8 t40;
    GM_ST(void *, (uint8_t *)&t40, (void *)(gm_slgf61fmeeof0));
    GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(27));
    gm_t9qkh0rsooc8d t41;
    GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)62ULL));
    gm_t0u0j6voh3loe t42 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t39, t41, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t42;
    uint8_t t43 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t43) {
    } else {
        memset(&(*(gm_tc8nsbqg6knif *)gm_out), 0, sizeof (*(gm_tc8nsbqg6knif *)gm_out));
        ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l10) + 4));
    {
        void * t45 = gm_l0;
        gm_f_parse_params_3g43t5f((void *)&gm_l11, (void *)NULL, cx, NULL, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t46 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t46) {
    } else {
        memset(&(*(gm_tc8nsbqg6knif *)gm_out), 0, sizeof (*(gm_tc8nsbqg6knif *)gm_out));
        ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l12), (((uint8_t *)&gm_l11) + 8), 24);
    }
    gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
    gm_l4 = t47;
    gm_l5 = ((void *)0);
    void * t48 = gm_l0;
    gm_t9qkh0rsooc8d t49;
    GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)61ULL));
    uint8_t t50 = gm_f_eat_qmock9g(t48, t49);
    if (t50) {
        {
            void * t51 = gm_l0;
            gm_f_parse_type_2m93dtq((void *)&gm_l13, (void *)NULL, cx, NULL, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t52 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
        if (t52) {
        } else {
            memset(&(*(gm_tc8nsbqg6knif *)gm_out), 0, sizeof (*(gm_tc8nsbqg6knif *)gm_out));
            ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t53 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l13) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t53;
        }
    }
    gm_l6 = ((void *)0);
    void * t54 = gm_l0;
    gm_t9qkh0rsooc8d t55;
    GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)22ULL));
    uint8_t t56 = gm_f_eat_qmock9g(t54, t55);
    if (t56) {
        {
            void * t57 = gm_l0;
            gm_f_parse_expr_bkb2n6e((void *)&gm_l14, (void *)NULL, cx, NULL, t57);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t58 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
        if (t58) {
        } else {
            memset(&(*(gm_tc8nsbqg6knif *)gm_out), 0, sizeof (*(gm_tc8nsbqg6knif *)gm_out));
            ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t59 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l14) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t59;
        }
    }
    {
        gm_t9qkh0rsooc8d t60 = gm_l3;
        gm_b16_8 t61 = gm_l4;
        void * t62 = gm_l5;
        void * t63 = gm_l6;
        void * t64 = gm_l0;
        uint32_t t65 = gm_l1;
        gm_t08olq97rscn3 t66 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l2));
        gm_tl874t2atnlh3 t67 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t64, t65));
        gm_tema2sg9jt2g9 t68;
        GM_ST(uint8_t, (uint8_t *)&t68 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t68 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t68 + 36, 0);
        GM_ST(uint32_t, (uint8_t *)&t68 + 84, 0);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t68 + 0), t66);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t68 + 32), t60);
        GM_ST(gm_b16_8, ((uint8_t *)&t68 + 40), t61);
        GM_ST(void *, ((uint8_t *)&t68 + 56), t62);
        GM_ST(void *, ((uint8_t *)&t68 + 64), t63);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t68 + 72), t67);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out))[0] = 0;
        GM_ST(gm_tema2sg9jt2g9, ((uint8_t *)&(*(gm_tc8nsbqg6knif *)gm_out) + 8), t68);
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
__attribute__((aligned(4))) void gm_f_parse_payload_vjr72b5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_payload_vjr72b5 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    uint8_t gm_l2; /* named */
    gm_toh0ootodhjue gm_l3; /* old */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_t08olq97rscn3 gm_l9; /* n */
    GM_STACK_CHECK(&F, 1926u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5si4verbkncp gm_l10;
    gm_t4jn8fl3lmk5k gm_l11;
    gm_t4jn8fl3lmk5k gm_l12;
    gm_t0u0j6voh3loe gm_l13;
    gm_t5asan7c3lidi gm_l14;
    gm_t5asan7c3lidi gm_l15;
    gm_t0u0j6voh3loe gm_l16;
    {
        void * t17 = gm_l0;
        uint32_t t18 = gm_f_lo_fp82gt4(t17);
        gm_l1 = t18;
        void * t19 = gm_l0;
        uint8_t t20 = gm_f_paren_has_colon_oeh66f1(t19);
        gm_l2 = t20;
        {
            void * t21 = gm_l0;
            gm_tm4pc0emhrv1g t22;
            gm_f_bump_q2i40re((void *)&t22, t21);
        }
        void * t23 = gm_l0;
        gm_toh0ootodhjue t24;
        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t24 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t24 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t25 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t23, GM_CONV(gm_cs3cuou245tr5f, t24)));
        gm_l3 = t25;
        {
            gm_trqfvmjtt4sij t26;
            gm_f_list_fvvkq82((void *)&t26, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_ld16_1;
            }
            F.l4 = t26;
        }
        {
            for (;;) {
                void * t27 = gm_l0;
                gm_t9qkh0rsooc8d t28;
                GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)63ULL));
                uint8_t t29 = gm_f_at_54906rm(t27, t28);
                uint8_t t30 = (uint8_t)!t29;
                if (!t30) {
                    goto gm_lb2;
                }
                {
                    uint8_t t31 = gm_l2;
                    if (t31) {
                        {
                            gm_trqfvmjtt4sij t32;
                            gm_f_list_mho6jfm((void *)&t32, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ld16_1;
                            }
                            F.l5 = t32;
                        }
                        {
                            void * t33 = (void *)((uint8_t *)&F.l5);
                            void * t34 = gm_l0;
                            gm_b16_8 t35;
                            GM_ST(void *, (uint8_t *)&t35, (void *)(gm_stjafkt8gs4e7));
                            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(12));
                            gm_f_parse_name_figjvbe((void *)&gm_l11, (void *)NULL, cx, NULL, t34, t35);
                            if (gm_unw.kind) {
                                goto gm_ld16_1;
                            }
                            uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
                            if (t36) {
                            } else {
                                memset(&F.ret, 0, sizeof F.ret);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld16_1;
                            }
                            gm_b0_1 t37 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t33, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l11) + 8)));
                            if (gm_unw.kind) {
                                goto gm_ld16_1;
                            }
                        }
                        {
                            for (;;) {
                                void * t38 = gm_l0;
                                gm_t9qkh0rsooc8d t39;
                                GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)57ULL));
                                uint8_t t40 = gm_f_eat_qmock9g(t38, t39);
                                if (!t40) {
                                    goto gm_lb5;
                                }
                                {
                                    void * t41 = (void *)((uint8_t *)&F.l5);
                                    void * t42 = gm_l0;
                                    gm_b16_8 t43;
                                    GM_ST(void *, (uint8_t *)&t43, (void *)(gm_stjafkt8gs4e7));
                                    GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(12));
                                    gm_f_parse_name_figjvbe((void *)&gm_l12, (void *)NULL, cx, NULL, t42, t43);
                                    if (gm_unw.kind) {
                                        goto gm_ld16_1;
                                    }
                                    uint8_t t44 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                                    if (t44) {
                                    } else {
                                        memset(&F.ret, 0, sizeof F.ret);
                                        ((uint8_t *)&F.ret)[0] = 1;
                                        GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                        goto gm_ld16_1;
                                    }
                                    gm_b0_1 t45 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t41, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l12) + 8)));
                                    if (gm_unw.kind) {
                                        goto gm_ld16_1;
                                    }
                                }
gm_lb7:;
                            }
                        }
gm_lb5:;
                        void * t46 = gm_l0;
                        gm_b16_8 t47;
                        GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sfuh3dki1la7r));
                        GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(31));
                        gm_t9qkh0rsooc8d t48;
                        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)56ULL));
                        gm_t0u0j6voh3loe t49 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t46, t48, t47);
                        if (gm_unw.kind) {
                            goto gm_ld16_1;
                        }
                        gm_l13 = t49;
                        uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                        if (t50) {
                        } else {
                            memset(&F.ret, 0, sizeof F.ret);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld16_1;
                        }
                        gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 4));
                        {
                            void * t52 = gm_l0;
                            gm_f_parse_type_2m93dtq((void *)&gm_l14, (void *)NULL, cx, NULL, t52);
                            if (gm_unw.kind) {
                                goto gm_ld16_1;
                            }
                        }
                        uint8_t t53 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                        if (t53) {
                        } else {
                            memset(&F.ret, 0, sizeof F.ret);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld16_1;
                        }
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l14) + 8), 96);
                        }
                        gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                        gm_l7 = t54;
                        gm_l8 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t55 = gm_l8;
                                uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint8_t t57 = (t55 < t56);
                                if (!t57) {
                                    goto gm_lb8;
                                }
                                {
                                    void * t58 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                    uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint64_t t60 = gm_l8;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l9), (((uint8_t *)t58) + (uintptr_t)t60 * 32), 32);
                                            }
                                            {
                                                void * t61 = (void *)((uint8_t *)&F.l4);
                                                gm_t08olq97rscn3 t62 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l9));
                                                gm_t1s75i08qtptd t63;
                                                GM_ST(uint8_t, (uint8_t *)&t63 + 33, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t63 + 34, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t63 + 36, 0);
                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t63), t62);
                                                ((uint8_t *)&t63)[32] = 1;
                                                gm_t5si4verbkncp t64 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l6));
                                                gm_t73fjcitlc1g0 t65;
                                                GM_ST(uint8_t, (uint8_t *)&t65 + 137, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t65 + 138, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t65 + 140, 0);
                                                GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t65 + 0), t63);
                                                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t65 + 40), t64);
                                                GM_ST(uint8_t, ((uint8_t *)&t65 + 136), ((uint8_t)0));
                                                gm_b0_1 t66 = gm_f_push_l8mrumu((void *)NULL, cx, NULL, t61, &t65);
                                                if (gm_unw.kind) {
                                                    goto gm_ld16_1;
                                                }
                                            }
                                            goto gm_lb11;
                                        }
gm_lb12:;
                                        gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 331, 13);
                                    }
gm_lb11:;
                                }
gm_lb10:;
                                uint64_t t67 = gm_l8;
                                uint64_t t68 = (uint64_t)((uint64_t)t67 + (uint64_t)((uint64_t)1ULL));
                                gm_l8 = t68;
                            }
                        }
gm_lb8:;
                    } else {
                        void * t69 = (void *)((uint8_t *)&F.l4);
                        gm_t1s75i08qtptd t70;
                        memset(&t70, 0, sizeof t70);
                        void * t71 = gm_l0;
                        gm_f_parse_type_2m93dtq((void *)&gm_l15, (void *)NULL, cx, NULL, t71);
                        if (gm_unw.kind) {
                            goto gm_ld16_1;
                        }
                        uint8_t t72 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                        if (t72) {
                        } else {
                            memset(&F.ret, 0, sizeof F.ret);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld16_1;
                        }
                        gm_t5si4verbkncp t73 = GM_LD(gm_t5si4verbkncp, (((uint8_t *)&gm_l15) + 8));
                        gm_t73fjcitlc1g0 t74;
                        GM_ST(uint8_t, (uint8_t *)&t74 + 137, 0);
                        GM_ST(uint16_t, (uint8_t *)&t74 + 138, 0);
                        GM_ST(uint32_t, (uint8_t *)&t74 + 140, 0);
                        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t74 + 0), t70);
                        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t74 + 40), t73);
                        GM_ST(uint8_t, ((uint8_t *)&t74 + 136), ((uint8_t)0));
                        gm_b0_1 t75 = gm_f_push_l8mrumu((void *)NULL, cx, NULL, t69, &t74);
                        if (gm_unw.kind) {
                            goto gm_ld16_1;
                        }
                    }
                    void * t76 = gm_l0;
                    gm_t9qkh0rsooc8d t77;
                    GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)57ULL));
                    uint8_t t78 = gm_f_eat_qmock9g(t76, t77);
                    uint8_t t79 = (uint8_t)!t78;
                    if (t79) {
                        goto gm_lb2;
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
        void * t80 = gm_l0;
        gm_b16_8 t81;
        GM_ST(void *, (uint8_t *)&t81, (void *)(gm_sa4plaoqbs4lg));
        GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(20));
        gm_t9qkh0rsooc8d t82;
        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)63ULL));
        gm_t0u0j6voh3loe t83 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t80, t82, t81);
        if (gm_unw.kind) {
            goto gm_ld16_1;
        }
        gm_l16 = t83;
        uint8_t t84 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
        if (t84) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld16_1;
        }
        gm_tl874t2atnlh3 t85 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l16) + 4));
        {
            {
                uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                uint8_t t87 = ((t86 == ((uint64_t)1ULL)));
                if (!t87) {
                    goto gm_lb14;
                }
                uint8_t t88 = gm_l2;
                uint8_t t89 = (uint8_t)!t88;
                if (!t89) {
                    goto gm_lb14;
                }
                {
                    void * t90 = GM_LD(void *, ((uint8_t *)&F.l4));
                    uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t91, gm_src8m8lg034q48k, 338, 46);
                    gm_t5si4verbkncp t92 = GM_LD(gm_t5si4verbkncp, ((((uint8_t *)t90) + (uintptr_t)((uint64_t)0ULL) * 144) + 40));
                    GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                    ((uint8_t *)&F.ret)[0] = 0;
                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.ret + 8), t92);
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld16_1;
                }
            }
gm_lb14:;
        }
gm_lb13:;
        {
            void * t93 = gm_l0;
            gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            void * t95 = gm_l0;
            uint32_t t96 = gm_l1;
            gm_tgred596vnmpr t97;
            memset(&t97, 0, sizeof t97);
            GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)10ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&t97 + 8), t94);
            gm_tl874t2atnlh3 t98 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t95, t96));
            gm_f_mk_expr_53qj7nd((void *)&gm_l10, t93, &t97, GM_CONV(gm_cseahvg8v7p0vs, t98));
        }
    }
    {
        void * t100 = gm_l0;
        gm_toh0ootodhjue t101 = gm_l3;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t100) + 128), t101);
    }
    goto gm_ls102;
gm_ld16_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t104 = gm_l0;
        gm_toh0ootodhjue t105 = gm_l3;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t104) + 128), t105);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls102:;
gm_lb1:;
    {
        gm_t5si4verbkncp t106 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&gm_l10));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t106);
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
inline __attribute__((aligned(4))) void gm_f_parse_struct_lit_86pp62c(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_struct_lit_86pp62c F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_th2lqbo77pvsc gm_l2; /* params */
    gm_b16_8 gm_l3; /* where_ */
    gm_b16_8 gm_l4; /* ms */
    gm_tl874t2atnlh3 gm_l5; /* whole */
    GM_STACK_CHECK(&F, 737u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l6;
    gm_tt7ek1a8bopcl gm_l7;
    gm_tt7ek1a8bopcl gm_l8;
    gm_t0u0j6voh3loe gm_l9;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqsb0jek355o9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_t9qkh0rsooc8d t4 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t5) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t6 = gm_l0;
    uint32_t t7 = gm_f_lo_fp82gt4(t6);
    gm_l1 = t7;
    {
        void * t8 = gm_l0;
        gm_tm4pc0emhrv1g t9;
        gm_f_bump_q2i40re((void *)&t9, t8);
    }
    {
        memset(&gm_l2, 0, sizeof gm_l2);
    }
    void * t10 = gm_l0;
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)62ULL));
    uint8_t t12 = gm_f_at_54906rm(t10, t11);
    if (t12) {
        {
            void * t13 = gm_l0;
            gm_f_parse_decl_params_ftnplpo((void *)&gm_l7, (void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
        if (t14) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t15);
            ((uint8_t *)&gm_l2)[16] = 1;
        }
    }
    {
        void * t16 = gm_l0;
        gm_f_parse_where_opt_a5p2ja6((void *)&gm_l8, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t17) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
    gm_l3 = t18;
    void * t19 = gm_l0;
    gm_b16_8 t20;
    GM_ST(void *, (uint8_t *)&t20, (void *)(gm_scmob1k27904r));
    GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(24));
    gm_t9qkh0rsooc8d t21;
    GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t22 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t19, t21, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t22;
    uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t23) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t24 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l9) + 4));
    void * t25 = gm_l0;
    gm_b16_8 t26 = gm_f_parse_struct_members_rj26glk((void *)NULL, cx, NULL, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t26;
    void * t27 = gm_l0;
    uint32_t t28 = gm_l1;
    gm_tl874t2atnlh3 t29 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t27, t28));
    gm_l5 = t29;
    {
        void * t30 = gm_l0;
        gm_b16_8 t31 = gm_l3;
        gm_b16_8 t32 = gm_l4;
        gm_tl874t2atnlh3 t33 = gm_l5;
        gm_th2lqbo77pvsc t34 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l2));
        gm_tj7j8jssama8n t35;
        GM_ST(uint32_t, (uint8_t *)&t35 + 68, 0);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t35 + 0), t34);
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 24), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 40), t32);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t35 + 56), t33);
        void * t36 = gm_f_new_hq21sop((void *)NULL, cx, NULL, &t35, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klmin0lakrd)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t37 = gm_l5;
        gm_tgred596vnmpr t38;
        memset(&t38, 0, sizeof t38);
        GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)31ULL));
        GM_ST(void *, ((uint8_t *)&t38 + 8), t36);
        gm_t5si4verbkncp t39;
        gm_f_mk_expr_53qj7nd((void *)&t39, t30, &t38, GM_CONV(gm_cseahvg8v7p0vs, t37));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t39);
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
inline __attribute__((aligned(4))) void gm_f_parse_struct_lit_86pp62c_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_struct_lit_86pp62c F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_th2lqbo77pvsc gm_l2; /* params */
    gm_b16_8 gm_l3; /* where_ */
    gm_b16_8 gm_l4; /* ms */
    gm_tl874t2atnlh3 gm_l5; /* whole */
    GM_STACK_CHECK(&F, 737u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l6;
    gm_tt7ek1a8bopcl gm_l7;
    gm_tt7ek1a8bopcl gm_l8;
    gm_t0u0j6voh3loe gm_l9;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqsb0jek355o9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_t9qkh0rsooc8d t4 = gm_f_deny_in_head_06d9o22_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t5) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t6 = gm_l0;
    uint32_t t7 = gm_f_lo_fp82gt4(t6);
    gm_l1 = t7;
    {
        void * t8 = gm_l0;
        gm_tm4pc0emhrv1g t9;
        gm_f_bump_q2i40re((void *)&t9, t8);
    }
    {
        memset(&gm_l2, 0, sizeof gm_l2);
    }
    void * t10 = gm_l0;
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)62ULL));
    uint8_t t12 = gm_f_at_54906rm(t10, t11);
    if (t12) {
        {
            void * t13 = gm_l0;
            gm_f_parse_decl_params_ftnplpo_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
        if (t14) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t15);
            ((uint8_t *)&gm_l2)[16] = 1;
        }
    }
    {
        void * t16 = gm_l0;
        gm_f_parse_where_opt_a5p2ja6_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t17) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
    gm_l3 = t18;
    void * t19 = gm_l0;
    gm_b16_8 t20;
    GM_ST(void *, (uint8_t *)&t20, (void *)(gm_scmob1k27904r));
    GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(24));
    gm_t9qkh0rsooc8d t21;
    GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t22 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t19, t21, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t22;
    uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t23) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t24 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l9) + 4));
    void * t25 = gm_l0;
    gm_b16_8 t26 = gm_f_parse_struct_members_rj26glk_sso7d0d((void *)NULL, cx, NULL, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t26;
    void * t27 = gm_l0;
    uint32_t t28 = gm_l1;
    gm_tl874t2atnlh3 t29 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t27, t28));
    gm_l5 = t29;
    {
        void * t30 = gm_l0;
        gm_b16_8 t31 = gm_l3;
        gm_b16_8 t32 = gm_l4;
        gm_tl874t2atnlh3 t33 = gm_l5;
        gm_th2lqbo77pvsc t34 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l2));
        gm_tj7j8jssama8n t35;
        GM_ST(uint32_t, (uint8_t *)&t35 + 68, 0);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t35 + 0), t34);
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 24), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 40), t32);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t35 + 56), t33);
        void * t36 = gm_f_new_hq21sop_sso7d0d((void *)NULL, cx, NULL, &t35, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klmin0lakrd)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t37 = gm_l5;
        gm_tgred596vnmpr t38;
        memset(&t38, 0, sizeof t38);
        GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)31ULL));
        GM_ST(void *, ((uint8_t *)&t38 + 8), t36);
        gm_t5si4verbkncp t39;
        gm_f_mk_expr_53qj7nd((void *)&t39, t30, &t38, GM_CONV(gm_cseahvg8v7p0vs, t37));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t39);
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
__attribute__((aligned(4))) void gm_f_parse_struct_member_7aem2to(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_struct_member_7aem2to F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_b16_8 gm_l2; /* attrs */
    gm_t9qkh0rsooc8d gm_l4; /* vis */
    uint8_t gm_l5; /* is_using */
    void * gm_l7; /* ty */
    void * gm_l8; /* default */
    GM_STACK_CHECK(&F, 1179u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tt7ek1a8bopcl gm_l9;
    gm_tcus0chk5r9uq gm_l10;
    gm_tcus0chk5r9uq gm_l11;
    gm_tpvsmearkkqf7 gm_l12;
    gm_t4jn8fl3lmk5k gm_l13;
    gm_t4jn8fl3lmk5k gm_l14;
    gm_t0u0j6voh3loe gm_l15;
    gm_t5asan7c3lidi gm_l16;
    gm_t5asan7c3lidi gm_l17;
    void * t7 = gm_l0;
    uint32_t t8 = gm_f_lo_fp82gt4(t7);
    gm_l1 = t8;
    {
        void * t9 = gm_l0;
        gm_f_parse_attrs_imvfdlq((void *)&gm_l9, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t10) {
    } else {
        memset(&(*(gm_t6gdobsbntbpm *)gm_out), 0, sizeof (*(gm_t6gdobsbntbpm *)gm_out));
        ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
    gm_l2 = t11;
    void * t12 = gm_l0;
    gm_t9qkh0rsooc8d t13;
    GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)29ULL));
    uint8_t t14 = gm_f_at_kw_p0r3sr9(t12, t13);
    if (t14) {
        {
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t17 = (((uint64_t)0ULL) < t16);
                if (t17) {
                    gm_tkacitepg5fk0 t18 = GM_LD(gm_tkacitepg5fk0, (((uint8_t *)t15) + (uintptr_t)((uint64_t)0ULL) * 72));
                    GM_ST(uint8_t, (uint8_t *)&gm_l10 + 73, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l10 + 74, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l10 + 76, 0);
                    GM_ST(gm_tkacitepg5fk0, ((uint8_t *)&gm_l10), t18);
                    ((uint8_t *)&gm_l10)[72] = 1;
                } else {
                    memset(&gm_l10, 0, sizeof gm_l10);
                }
                {
                    memmove(((uint8_t *)&gm_l11), ((uint8_t *)&gm_l10), 80);
                }
                uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l11))[72] != 0);
                if (!t19) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l11), 72);
                }
                void * t20 = gm_l0;
                gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l3) + 56));
                gm_b16_8 t22;
                GM_ST(void *, (uint8_t *)&t22, (void *)(gm_s476hgsnn8633));
                GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(46));
                gm_b0_1 t23 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t20, t21, t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t24 = gm_l0;
        gm_f_parse_struct_when_4imfqc2((void *)&(*(gm_t6gdobsbntbpm *)gm_out), (void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t25 = gm_l0;
    gm_tpvsmearkkqf7 t26 = gm_f_parse_visibility_j571nt0((void *)NULL, cx, NULL, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t26;
    uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t27) {
    } else {
        memset(&(*(gm_t6gdobsbntbpm *)gm_out), 0, sizeof (*(gm_t6gdobsbntbpm *)gm_out));
        ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_t9qkh0rsooc8d t28 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l12) + 1));
    gm_l4 = t28;
    void * t29 = gm_l0;
    gm_t9qkh0rsooc8d t30;
    GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)28ULL));
    uint8_t t31 = gm_f_eat_kw_tvv0v3e(t29, t30);
    gm_l5 = t31;
    {
        gm_trqfvmjtt4sij t32;
        gm_f_list_mho6jfm((void *)&t32, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t32;
    }
    {
        void * t33 = (void *)((uint8_t *)&F.l6);
        void * t34 = gm_l0;
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_stjafkt8gs4e7));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(12));
        gm_f_parse_name_figjvbe((void *)&gm_l13, (void *)NULL, cx, NULL, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
        if (t36) {
        } else {
            memset(&(*(gm_t6gdobsbntbpm *)gm_out), 0, sizeof (*(gm_t6gdobsbntbpm *)gm_out));
            ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_b0_1 t37 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t33, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l13) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t38 = gm_l0;
            gm_t9qkh0rsooc8d t39;
            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)57ULL));
            uint8_t t40 = gm_f_eat_qmock9g(t38, t39);
            if (!t40) {
                goto gm_lb3;
            }
            {
                void * t41 = (void *)((uint8_t *)&F.l6);
                void * t42 = gm_l0;
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_stjafkt8gs4e7));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(12));
                gm_f_parse_name_figjvbe((void *)&gm_l14, (void *)NULL, cx, NULL, t42, t43);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t44 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                if (t44) {
                } else {
                    memset(&(*(gm_t6gdobsbntbpm *)gm_out), 0, sizeof (*(gm_t6gdobsbntbpm *)gm_out));
                    ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_b0_1 t45 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t41, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l14) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    void * t46 = gm_l0;
    gm_b16_8 t47;
    GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sfuh3dki1la7r));
    GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(31));
    gm_t9qkh0rsooc8d t48;
    GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)56ULL));
    gm_t0u0j6voh3loe t49 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t46, t48, t47);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t49;
    uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (t50) {
    } else {
        memset(&(*(gm_t6gdobsbntbpm *)gm_out), 0, sizeof (*(gm_t6gdobsbntbpm *)gm_out));
        ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l15) + 4));
    {
        void * t52 = gm_l0;
        gm_f_parse_type_2m93dtq((void *)&gm_l16, (void *)NULL, cx, NULL, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t53 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
    if (t53) {
    } else {
        memset(&(*(gm_t6gdobsbntbpm *)gm_out), 0, sizeof (*(gm_t6gdobsbntbpm *)gm_out));
        ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t54 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l16) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t54;
    }
    gm_l8 = ((void *)0);
    void * t55 = gm_l0;
    gm_t9qkh0rsooc8d t56;
    GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)22ULL));
    uint8_t t57 = gm_f_eat_qmock9g(t55, t56);
    if (t57) {
        {
            void * t58 = gm_l0;
            gm_f_parse_expr_bkb2n6e((void *)&gm_l17, (void *)NULL, cx, NULL, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t59 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
        if (t59) {
        } else {
            memset(&(*(gm_t6gdobsbntbpm *)gm_out), 0, sizeof (*(gm_t6gdobsbntbpm *)gm_out));
            ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t60 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l17) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t60;
        }
    }
    {
        gm_b16_8 t61 = gm_l2;
        gm_t9qkh0rsooc8d t62 = gm_l4;
        uint8_t t63 = gm_l5;
        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        void * t65 = gm_l7;
        void * t66 = gm_l8;
        void * t67 = gm_l0;
        uint32_t t68 = gm_l1;
        gm_tl874t2atnlh3 t69 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t67, t68));
        gm_t24301fas1b2a t70;
        GM_ST(uint16_t, (uint8_t *)&t70 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t70 + 20, 0);
        GM_ST(uint32_t, (uint8_t *)&t70 + 68, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t61);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t70 + 16), t62);
        GM_ST(uint8_t, ((uint8_t *)&t70 + 17), t63);
        GM_ST(gm_b16_8, ((uint8_t *)&t70 + 24), t64);
        GM_ST(void *, ((uint8_t *)&t70 + 40), t65);
        GM_ST(void *, ((uint8_t *)&t70 + 48), t66);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t70 + 56), t69);
        gm_tfc3oljlofib6 t71;
        GM_ST(uint8_t, (uint8_t *)&t71 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t71 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t24301fas1b2a, ((uint8_t *)&t71 + 8), t70);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out))[0] = 0;
        GM_ST(gm_tfc3oljlofib6, ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 8), t71);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_parse_struct_members_rj26glk(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_parse_struct_members_rj26glk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_parse_struct_when_4imfqc2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_struct_when_4imfqc2 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l2; /* cond */
    gm_b16_8 gm_l3; /* then */
    gm_th2lqbo77pvsc gm_l4; /* else_ */
    GM_STACK_CHECK(&F, 663u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l5;
    gm_t0u0j6voh3loe gm_l6;
    gm_t0u0j6voh3loe gm_l7;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    {
        void * t4 = gm_l0;
        gm_tm4pc0emhrv1g t5;
        gm_f_bump_q2i40re((void *)&t5, t4);
    }
    {
        void * t6 = gm_l0;
        gm_f_parse_head_expr_6sofdhn((void *)&gm_l5, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_t6gdobsbntbpm *)gm_out), 0, sizeof (*(gm_t6gdobsbntbpm *)gm_out));
        ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t8 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l5) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t8;
    }
    void * t9 = gm_l0;
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_se7h6nse0tc33));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(25));
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t12 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t9, t11, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t12;
    uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t13) {
    } else {
        memset(&(*(gm_t6gdobsbntbpm *)gm_out), 0, sizeof (*(gm_t6gdobsbntbpm *)gm_out));
        ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 4));
    void * t15 = gm_l0;
    gm_b16_8 t16 = gm_f_parse_struct_members_rj26glk((void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t16;
    {
        memset(&gm_l4, 0, sizeof gm_l4);
    }
    void * t17 = gm_l0;
    gm_t9qkh0rsooc8d t18;
    GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)6ULL));
    uint8_t t19 = gm_f_eat_kw_tvv0v3e(t17, t18);
    if (t19) {
        void * t20 = gm_l0;
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_skusvrbuvvp37));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(12));
        gm_t9qkh0rsooc8d t22;
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)66ULL));
        gm_t0u0j6voh3loe t23 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t20, t22, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t23;
        uint8_t t24 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
        if (t24) {
        } else {
            memset(&(*(gm_t6gdobsbntbpm *)gm_out), 0, sizeof (*(gm_t6gdobsbntbpm *)gm_out));
            ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 4));
        void * t26 = gm_l0;
        gm_b16_8 t27 = gm_f_parse_struct_members_rj26glk((void *)NULL, cx, NULL, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l4), t27);
        ((uint8_t *)&gm_l4)[16] = 1;
    }
    {
        void * t28 = gm_l2;
        gm_b16_8 t29 = gm_l3;
        void * t30 = gm_l0;
        uint32_t t31 = gm_l1;
        gm_th2lqbo77pvsc t32 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l4));
        gm_tl874t2atnlh3 t33 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t30, t31));
        gm_t7bjbmukv26e7 t34;
        GM_ST(uint32_t, (uint8_t *)&t34 + 60, 0);
        GM_ST(void *, ((uint8_t *)&t34 + 0), t28);
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 8), t29);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t34 + 24), t32);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t34 + 48), t33);
        gm_tfc3oljlofib6 t35;
        GM_ST(uint8_t, (uint8_t *)&t35 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t35 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t35 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t35 + 72, 0);
        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t7bjbmukv26e7, ((uint8_t *)&t35 + 8), t34);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out))[0] = 0;
        GM_ST(gm_tfc3oljlofib6, ((uint8_t *)&(*(gm_t6gdobsbntbpm *)gm_out) + 8), t35);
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
__attribute__((aligned(4))) void gm_f_parse_untagged_union_6vrru2r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_untagged_union_6vrru2r F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_tl874t2atnlh3 gm_l2; /* kw */
    gm_th2lqbo77pvsc gm_l3; /* params */
    gm_b16_8 gm_l4; /* fields */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t08olq97rscn3 gm_l12; /* n */
    gm_tl874t2atnlh3 gm_l14; /* whole */
    GM_STACK_CHECK(&F, 1621u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l17;
    gm_tm4pc0emhrv1g gm_l18;
    gm_tt7ek1a8bopcl gm_l19;
    gm_t0u0j6voh3loe gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    void * t18 = gm_l0;
    gm_b16_8 t19;
    GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sapag1m4a00vt));
    GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(15));
    gm_t9qkh0rsooc8d t20 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l17 = t20;
    uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
    if (t21) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t22 = gm_l0;
    uint32_t t23 = gm_f_lo_fp82gt4(t22);
    gm_l1 = t23;
    {
        void * t24 = gm_l0;
        gm_f_bump_q2i40re((void *)&gm_l18, t24);
    }
    gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l18) + 32));
    gm_l2 = t25;
    {
        memset(&gm_l3, 0, sizeof gm_l3);
    }
    void * t26 = gm_l0;
    gm_t9qkh0rsooc8d t27;
    GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)62ULL));
    uint8_t t28 = gm_f_at_54906rm(t26, t27);
    if (t28) {
        {
            void * t29 = gm_l0;
            gm_f_parse_decl_params_ftnplpo((void *)&gm_l19, (void *)NULL, cx, NULL, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t30 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
        if (t30) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l19) + 8));
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l3), t31);
            ((uint8_t *)&gm_l3)[16] = 1;
        }
    }
    void * t32 = gm_l0;
    gm_b16_8 t33;
    GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s8qn6r2vquv2d));
    GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(23));
    gm_t9qkh0rsooc8d t34;
    GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t35 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t32, t34, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l20 = t35;
    uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
    if (t36) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t37 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l20) + 4));
    void * t38 = gm_l0;
    gm_b16_8 t39 = gm_f_parse_struct_members_rj26glk((void *)NULL, cx, NULL, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t39;
    {
        gm_trqfvmjtt4sij t40;
        gm_f_list_g2q4cds((void *)&t40, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t40;
    }
    gm_b16_8 t41 = gm_l4;
    gm_l6 = t41;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t42 = gm_l7;
            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t44 = (t42 < t43);
            if (!t44) {
                goto gm_lb1;
            }
            {
                void * t45 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t47 = gm_l7;
                {
                    {
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)t45) + (uintptr_t)t47 * 80), 80);
                        {
                            {
                                uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                uint8_t t49 = (uint8_t)(t48 == ((uint8_t)0ULL));
                                if (!t49) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l9), (((uint8_t *)&F.l8) + 8), 72);
                                uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                uint8_t t51 = (t50 > ((uint64_t)0ULL));
                                if (t51) {
                                    gm_l23 = ((uint8_t)1);
                                } else {
                                    uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 17));
                                    gm_l23 = t52;
                                }
                                uint8_t t53 = gm_l23;
                                if (t53) {
                                    gm_l22 = ((uint8_t)1);
                                } else {
                                    gm_t9qkh0rsooc8d t54 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l9) + 16));
                                    uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&t54) + 0));
                                    uint8_t t56 = (uint8_t)(!(t55 == ((uint8_t)0ULL)));
                                    gm_t9qkh0rsooc8d t57;
                                    GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)0ULL));
                                    gm_l22 = t56;
                                }
                                uint8_t t58 = gm_l22;
                                if (t58) {
                                    gm_l21 = ((uint8_t)1);
                                } else {
                                    {
                                        {
                                            uint8_t t59 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l9) + 48)) != 0);
                                            if (t59) {
                                                goto gm_lb9;
                                            }
                                            gm_l24 = ((uint8_t)0);
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                        {
                                            gm_l24 = ((uint8_t)1);
                                            goto gm_lb8;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 375, 81);
                                    }
gm_lb8:;
                                    uint8_t t60 = gm_l24;
                                    gm_l21 = t60;
                                }
                                uint8_t t61 = gm_l21;
                                if (t61) {
                                    void * t62 = gm_l0;
                                    gm_tl874t2atnlh3 t63 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l9) + 56));
                                    gm_b16_8 t64;
                                    GM_ST(void *, (uint8_t *)&t64, (void *)(gm_si5ddoul1aupc));
                                    GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(45));
                                    gm_b0_1 t65 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t62, t63, t64);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                gm_b16_8 t66 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 24));
                                gm_l10 = t66;
                                gm_l11 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t67 = gm_l11;
                                        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                        uint8_t t69 = (t67 < t68);
                                        if (!t69) {
                                            goto gm_lb11;
                                        }
                                        {
                                            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                            uint64_t t72 = gm_l11;
                                            {
                                                {
                                                    {
                                                        memmove(((uint8_t *)&gm_l12), (((uint8_t *)t70) + (uintptr_t)t72 * 32), 32);
                                                    }
                                                    {
                                                        void * t73 = (void *)((uint8_t *)&F.l5);
                                                        void * t74 = GM_LD(void *, (((uint8_t *)&F.l9) + 40));
                                                        gm_tl874t2atnlh3 t75 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l9) + 56));
                                                        gm_t08olq97rscn3 t76 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l12));
                                                        gm_tnljbma3s3h16 t77;
                                                        GM_ST(uint32_t, (uint8_t *)&t77 + 60, 0);
                                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t77 + 0), t76);
                                                        GM_ST(void *, ((uint8_t *)&t77 + 32), t74);
                                                        GM_ST(void *, ((uint8_t *)&t77 + 40), ((void *)0));
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t77 + 48), t75);
                                                        gm_tnc9an6m64suj t78;
                                                        GM_ST(uint8_t, (uint8_t *)&t78 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t78 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t78 + 4, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)0ULL));
                                                        GM_ST(gm_tnljbma3s3h16, ((uint8_t *)&t78 + 8), t77);
                                                        gm_b0_1 t79 = gm_f_push_imcrlr1((void *)NULL, cx, NULL, t73, &t78);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb14;
                                                }
gm_lb15:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 378, 17);
                                            }
gm_lb14:;
                                        }
gm_lb13:;
                                        uint64_t t80 = gm_l11;
                                        uint64_t t81 = (uint64_t)((uint64_t)t80 + (uint64_t)((uint64_t)1ULL));
                                        gm_l11 = t81;
                                    }
                                }
gm_lb11:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                uint8_t t83 = (uint8_t)(t82 == ((uint8_t)1ULL));
                                if (!t83) {
                                    goto gm_lb16;
                                }
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)&F.l8) + 8), 64);
                                void * t84 = gm_l0;
                                gm_tl874t2atnlh3 t85 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l13) + 48));
                                gm_b16_8 t86;
                                GM_ST(void *, (uint8_t *)&t86, (void *)(gm_sh4j9m5v9u1gn));
                                GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(33));
                                gm_b0_1 t87 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t84, t85, t86);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 373, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 372, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t88 = gm_l7;
            uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t89;
        }
    }
gm_lb1:;
    void * t90 = gm_l0;
    uint32_t t91 = gm_l1;
    gm_tl874t2atnlh3 t92 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t90, t91));
    gm_l14 = t92;
    {
        void * t93 = gm_l0;
        gm_th2lqbo77pvsc t94 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l3));
        gm_b16_8 t95 = gm_f_empty_slice_3jt8vgk();
        gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_tl874t2atnlh3 t97 = gm_l14;
        gm_tg8732ngbnf0p t98;
        GM_ST(uint32_t, (uint8_t *)&t98 + 76, 0);
        GM_ST(void *, ((uint8_t *)&t98 + 0), ((void *)0));
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t98 + 8), t94);
        GM_ST(gm_b16_8, ((uint8_t *)&t98 + 32), t95);
        GM_ST(gm_b16_8, ((uint8_t *)&t98 + 48), t96);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t98 + 64), t97);
        void * t99 = gm_f_new_jpqes5m((void *)NULL, cx, NULL, &t98, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k26087qrbis)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t100 = gm_l14;
        gm_tgred596vnmpr t101;
        memset(&t101, 0, sizeof t101);
        GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)32ULL));
        GM_ST(void *, ((uint8_t *)&t101 + 8), t99);
        gm_f_mk_expr_53qj7nd((void *)&F.l15, t93, &t101, GM_CONV(gm_cseahvg8v7p0vs, t100));
    }
    {
        gm_trqfvmjtt4sij t102;
        gm_f_list_18sm81j((void *)&t102, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t102;
    }
    {
        void * t103 = (void *)((uint8_t *)&F.l16);
        gm_b16_8 t104;
        GM_ST(void *, (uint8_t *)&t104, (void *)(gm_suuv0qpi4v4e4));
        GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(7));
        gm_tl874t2atnlh3 t105 = gm_l2;
        gm_t08olq97rscn3 t106;
        GM_ST(uint32_t, (uint8_t *)&t106 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 0), t104);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t106 + 16), t105);
        gm_th2lqbo77pvsc t107;
        memset(&t107, 0, sizeof t107);
        gm_tl874t2atnlh3 t108 = gm_l2;
        gm_tkacitepg5fk0 t109;
        GM_ST(uint32_t, (uint8_t *)&t109 + 68, 0);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t109 + 0), t106);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t109 + 32), t107);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t109 + 56), t108);
        gm_b0_1 t110 = gm_f_push_9cfi95o((void *)NULL, cx, NULL, t103, &t109);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t111 = gm_l0;
        gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
        void * t113 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l15)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tpe1hv3fekn05 t114;
        GM_ST(gm_b16_8, ((uint8_t *)&t114 + 0), t112);
        GM_ST(void *, ((uint8_t *)&t114 + 16), t113);
        gm_tl874t2atnlh3 t115 = gm_l14;
        gm_tgred596vnmpr t116;
        memset(&t116, 0, sizeof t116);
        GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)34ULL));
        GM_ST(gm_tpe1hv3fekn05, ((uint8_t *)&t116 + 8), t114);
        gm_t5si4verbkncp t117;
        gm_f_mk_expr_53qj7nd((void *)&t117, t111, &t116, GM_CONV(gm_cseahvg8v7p0vs, t115));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t117);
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
__attribute__((aligned(4))) void gm_f_parse_untagged_union_6vrru2r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_untagged_union_6vrru2r F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_tl874t2atnlh3 gm_l2; /* kw */
    gm_th2lqbo77pvsc gm_l3; /* params */
    gm_b16_8 gm_l4; /* fields */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t08olq97rscn3 gm_l12; /* n */
    gm_tl874t2atnlh3 gm_l14; /* whole */
    GM_STACK_CHECK(&F, 1621u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l17;
    gm_tm4pc0emhrv1g gm_l18;
    gm_tt7ek1a8bopcl gm_l19;
    gm_t0u0j6voh3loe gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    void * t18 = gm_l0;
    gm_b16_8 t19;
    GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sapag1m4a00vt));
    GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(15));
    gm_t9qkh0rsooc8d t20 = gm_f_deny_in_head_06d9o22_sso7d0d((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l17 = t20;
    uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
    if (t21) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t22 = gm_l0;
    uint32_t t23 = gm_f_lo_fp82gt4(t22);
    gm_l1 = t23;
    {
        void * t24 = gm_l0;
        gm_f_bump_q2i40re((void *)&gm_l18, t24);
    }
    gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l18) + 32));
    gm_l2 = t25;
    {
        memset(&gm_l3, 0, sizeof gm_l3);
    }
    void * t26 = gm_l0;
    gm_t9qkh0rsooc8d t27;
    GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)62ULL));
    uint8_t t28 = gm_f_at_54906rm(t26, t27);
    if (t28) {
        {
            void * t29 = gm_l0;
            gm_f_parse_decl_params_ftnplpo_sso7d0d((void *)&gm_l19, (void *)NULL, cx, NULL, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t30 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
        if (t30) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l19) + 8));
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l3), t31);
            ((uint8_t *)&gm_l3)[16] = 1;
        }
    }
    void * t32 = gm_l0;
    gm_b16_8 t33;
    GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s8qn6r2vquv2d));
    GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(23));
    gm_t9qkh0rsooc8d t34;
    GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t35 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t32, t34, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l20 = t35;
    uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
    if (t36) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t37 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l20) + 4));
    void * t38 = gm_l0;
    gm_b16_8 t39 = gm_f_parse_struct_members_rj26glk_sso7d0d((void *)NULL, cx, NULL, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t39;
    {
        gm_trqfvmjtt4sij t40;
        gm_f_list_g2q4cds_sso7d0d((void *)&t40, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t40;
    }
    gm_b16_8 t41 = gm_l4;
    gm_l6 = t41;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t42 = gm_l7;
            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t44 = (t42 < t43);
            if (!t44) {
                goto gm_lb1;
            }
            {
                void * t45 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t47 = gm_l7;
                {
                    {
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)t45) + (uintptr_t)t47 * 80), 80);
                        {
                            {
                                uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                uint8_t t49 = (uint8_t)(t48 == ((uint8_t)0ULL));
                                if (!t49) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l9), (((uint8_t *)&F.l8) + 8), 72);
                                uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                uint8_t t51 = (t50 > ((uint64_t)0ULL));
                                if (t51) {
                                    gm_l23 = ((uint8_t)1);
                                } else {
                                    uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 17));
                                    gm_l23 = t52;
                                }
                                uint8_t t53 = gm_l23;
                                if (t53) {
                                    gm_l22 = ((uint8_t)1);
                                } else {
                                    gm_t9qkh0rsooc8d t54 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l9) + 16));
                                    uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&t54) + 0));
                                    uint8_t t56 = (uint8_t)(!(t55 == ((uint8_t)0ULL)));
                                    gm_t9qkh0rsooc8d t57;
                                    GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)0ULL));
                                    gm_l22 = t56;
                                }
                                uint8_t t58 = gm_l22;
                                if (t58) {
                                    gm_l21 = ((uint8_t)1);
                                } else {
                                    {
                                        {
                                            uint8_t t59 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l9) + 48)) != 0);
                                            if (t59) {
                                                goto gm_lb9;
                                            }
                                            gm_l24 = ((uint8_t)0);
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                        {
                                            gm_l24 = ((uint8_t)1);
                                            goto gm_lb8;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 375, 81);
                                    }
gm_lb8:;
                                    uint8_t t60 = gm_l24;
                                    gm_l21 = t60;
                                }
                                uint8_t t61 = gm_l21;
                                if (t61) {
                                    void * t62 = gm_l0;
                                    gm_tl874t2atnlh3 t63 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l9) + 56));
                                    gm_b16_8 t64;
                                    GM_ST(void *, (uint8_t *)&t64, (void *)(gm_si5ddoul1aupc));
                                    GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(45));
                                    gm_b0_1 t65 = gm_f_report_djvi2hf_sso7d0d((void *)NULL, cx, NULL, t62, t63, t64);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                gm_b16_8 t66 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 24));
                                gm_l10 = t66;
                                gm_l11 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t67 = gm_l11;
                                        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                        uint8_t t69 = (t67 < t68);
                                        if (!t69) {
                                            goto gm_lb11;
                                        }
                                        {
                                            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                            uint64_t t72 = gm_l11;
                                            {
                                                {
                                                    {
                                                        memmove(((uint8_t *)&gm_l12), (((uint8_t *)t70) + (uintptr_t)t72 * 32), 32);
                                                    }
                                                    {
                                                        void * t73 = (void *)((uint8_t *)&F.l5);
                                                        void * t74 = GM_LD(void *, (((uint8_t *)&F.l9) + 40));
                                                        gm_tl874t2atnlh3 t75 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l9) + 56));
                                                        gm_t08olq97rscn3 t76 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l12));
                                                        gm_tnljbma3s3h16 t77;
                                                        GM_ST(uint32_t, (uint8_t *)&t77 + 60, 0);
                                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t77 + 0), t76);
                                                        GM_ST(void *, ((uint8_t *)&t77 + 32), t74);
                                                        GM_ST(void *, ((uint8_t *)&t77 + 40), ((void *)0));
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t77 + 48), t75);
                                                        gm_tnc9an6m64suj t78;
                                                        GM_ST(uint8_t, (uint8_t *)&t78 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t78 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t78 + 4, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)0ULL));
                                                        GM_ST(gm_tnljbma3s3h16, ((uint8_t *)&t78 + 8), t77);
                                                        gm_b0_1 t79 = gm_f_push_imcrlr1_sso7d0d((void *)NULL, cx, NULL, t73, &t78);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb14;
                                                }
gm_lb15:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 378, 17);
                                            }
gm_lb14:;
                                        }
gm_lb13:;
                                        uint64_t t80 = gm_l11;
                                        uint64_t t81 = (uint64_t)((uint64_t)t80 + (uint64_t)((uint64_t)1ULL));
                                        gm_l11 = t81;
                                    }
                                }
gm_lb11:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                uint8_t t83 = (uint8_t)(t82 == ((uint8_t)1ULL));
                                if (!t83) {
                                    goto gm_lb16;
                                }
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)&F.l8) + 8), 64);
                                void * t84 = gm_l0;
                                gm_tl874t2atnlh3 t85 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l13) + 48));
                                gm_b16_8 t86;
                                GM_ST(void *, (uint8_t *)&t86, (void *)(gm_sh4j9m5v9u1gn));
                                GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(33));
                                gm_b0_1 t87 = gm_f_report_djvi2hf_sso7d0d((void *)NULL, cx, NULL, t84, t85, t86);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 373, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8m8lg034q48k, 372, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t88 = gm_l7;
            uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t89;
        }
    }
gm_lb1:;
    void * t90 = gm_l0;
    uint32_t t91 = gm_l1;
    gm_tl874t2atnlh3 t92 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t90, t91));
    gm_l14 = t92;
    {
        void * t93 = gm_l0;
        gm_th2lqbo77pvsc t94 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l3));
        gm_b16_8 t95 = gm_f_empty_slice_3jt8vgk();
        gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_tl874t2atnlh3 t97 = gm_l14;
        gm_tg8732ngbnf0p t98;
        GM_ST(uint32_t, (uint8_t *)&t98 + 76, 0);
        GM_ST(void *, ((uint8_t *)&t98 + 0), ((void *)0));
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t98 + 8), t94);
        GM_ST(gm_b16_8, ((uint8_t *)&t98 + 32), t95);
        GM_ST(gm_b16_8, ((uint8_t *)&t98 + 48), t96);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t98 + 64), t97);
        void * t99 = gm_f_new_jpqes5m_sso7d0d((void *)NULL, cx, NULL, &t98, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k26087qrbis)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t100 = gm_l14;
        gm_tgred596vnmpr t101;
        memset(&t101, 0, sizeof t101);
        GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)32ULL));
        GM_ST(void *, ((uint8_t *)&t101 + 8), t99);
        gm_f_mk_expr_53qj7nd((void *)&F.l15, t93, &t101, GM_CONV(gm_cseahvg8v7p0vs, t100));
    }
    {
        gm_trqfvmjtt4sij t102;
        gm_f_list_18sm81j_sso7d0d((void *)&t102, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t102;
    }
    {
        void * t103 = (void *)((uint8_t *)&F.l16);
        gm_b16_8 t104;
        GM_ST(void *, (uint8_t *)&t104, (void *)(gm_suuv0qpi4v4e4));
        GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(7));
        gm_tl874t2atnlh3 t105 = gm_l2;
        gm_t08olq97rscn3 t106;
        GM_ST(uint32_t, (uint8_t *)&t106 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 0), t104);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t106 + 16), t105);
        gm_th2lqbo77pvsc t107;
        memset(&t107, 0, sizeof t107);
        gm_tl874t2atnlh3 t108 = gm_l2;
        gm_tkacitepg5fk0 t109;
        GM_ST(uint32_t, (uint8_t *)&t109 + 68, 0);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t109 + 0), t106);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t109 + 32), t107);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t109 + 56), t108);
        gm_b0_1 t110 = gm_f_push_9cfi95o_sso7d0d((void *)NULL, cx, NULL, t103, &t109);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t111 = gm_l0;
        gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
        void * t113 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l15)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tpe1hv3fekn05 t114;
        GM_ST(gm_b16_8, ((uint8_t *)&t114 + 0), t112);
        GM_ST(void *, ((uint8_t *)&t114 + 16), t113);
        gm_tl874t2atnlh3 t115 = gm_l14;
        gm_tgred596vnmpr t116;
        memset(&t116, 0, sizeof t116);
        GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)34ULL));
        GM_ST(gm_tpe1hv3fekn05, ((uint8_t *)&t116 + 8), t114);
        gm_t5si4verbkncp t117;
        gm_f_mk_expr_53qj7nd((void *)&t117, t111, &t116, GM_CONV(gm_cseahvg8v7p0vs, t115));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t117);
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
