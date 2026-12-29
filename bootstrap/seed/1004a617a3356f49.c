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
typedef struct gm_cs6mnftt383dnt { void * f0; void * f1; } gm_cs6mnftt383dnt;
typedef struct gm_cs7g99776jhl5b { int64_t f0; uint64_t f1; } gm_cs7g99776jhl5b;
typedef struct gm_csfq64m1m1rt6m { int64_t f0; } gm_csfq64m1m1rt6m;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { int64_t f0; uint64_t f1; } gm_tcva7d32r7rjb;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { double f0; uint8_t f1; uint8_t pe[7]; } gm_th2bqc58ss467;
typedef struct { uint8_t f0; union { uint8_t v0; } f1; } gm_tk5oh6c9vhlab;
typedef struct { int64_t f0; } gm_tm98ap4112hee;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
typedef struct { uint8_t a[4096]; } gm_tpbv7nqggnvqr;
_Static_assert(sizeof(gm_cs6mnftt383dnt) == 16 && _Alignof(gm_cs6mnftt383dnt) == 8 && offsetof(gm_cs6mnftt383dnt, f0) == 0 && offsetof(gm_cs6mnftt383dnt, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_cs7g99776jhl5b) == 16 && _Alignof(gm_cs7g99776jhl5b) == 8 && offsetof(gm_cs7g99776jhl5b, f0) == 0 && offsetof(gm_cs7g99776jhl5b, f1) == 8, "layout of `Forked`");
_Static_assert(sizeof(gm_csfq64m1m1rt6m) == 8 && _Alignof(gm_csfq64m1m1rt6m) == 8 && offsetof(gm_csfq64m1m1rt6m, f0) == 0, "layout of `Thread`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct gm_cssufuop7ld70p { gm_cs6mnftt383dnt f0; } gm_cssufuop7ld70p;
typedef struct { gm_t3mf58gv9kf3n f0; } gm_t2cmv53p8kr8d;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint8_t v0; gm_b16_8 v1; } f1; } gm_t5b1mch1fecuc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_b16_8 v1; } f1; } gm_t5uv522f0p612;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_tm98ap4112hee v1; } f1; } gm_t62ebbi2i5rkd;
typedef struct { gm_tcva7d32r7rjb f0; uint8_t f1; uint8_t pe[7]; } gm_t6did6ki92he6;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint64_t f0; uint8_t f1; uint8_t p2[7]; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; uint8_t f5; uint8_t pe[7]; } gm_ta606rss5bi4r;
_Static_assert(sizeof(gm_tcva7d32r7rjb) == 16 && _Alignof(gm_tcva7d32r7rjb) == 8 && offsetof(gm_tcva7d32r7rjb, f0) == 0 && offsetof(gm_tcva7d32r7rjb, f1) == 8, "layout of `(i64, u64)`");
typedef struct { void * f0; uint8_t f1; uint8_t p2[7]; uint64_t f2; uint64_t f3; gm_tf5srh4mp4b3i f4; uint8_t f5; uint8_t f6; uint8_t p7[6]; uint64_t f7; } gm_tdpsdtcbudbml;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_th2bqc58ss467) == 16 && _Alignof(gm_th2bqc58ss467) == 8 && offsetof(gm_th2bqc58ss467, f0) == 0 && offsetof(gm_th2bqc58ss467, f1) == 8, "layout of `?f64`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
_Static_assert(sizeof(gm_tk5oh6c9vhlab) == 2 && _Alignof(gm_tk5oh6c9vhlab) == 1 && offsetof(gm_tk5oh6c9vhlab, f0) == 0 && offsetof(gm_tk5oh6c9vhlab, f1) == 1, "layout of `u8!()`");
typedef struct { gm_t9805qtonbsag f0; gm_t9805qtonbsag f1; gm_t9805qtonbsag f2; gm_t9805qtonbsag f3; } gm_tk8ebsa8coi4p;
_Static_assert(sizeof(gm_tm98ap4112hee) == 8 && _Alignof(gm_tm98ap4112hee) == 8 && offsetof(gm_tm98ap4112hee, f0) == 0, "layout of `File`");
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
_Static_assert(sizeof(gm_tpbv7nqggnvqr) == 4096 && _Alignof(gm_tpbv7nqggnvqr) == 1 && offsetof(gm_tpbv7nqggnvqr, a) == 0, "layout of `[4096]u8`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; uint8_t f3; uint8_t pe[7]; } gm_ts1lka1v5g5ua;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; } f1; } gm_ttln0d0hd70en;
_Static_assert(sizeof(gm_cssufuop7ld70p) == 16 && _Alignof(gm_cssufuop7ld70p) == 8 && offsetof(gm_cssufuop7ld70p, f0) == 0, "layout of `Trapping`");
_Static_assert(sizeof(gm_t2cmv53p8kr8d) == 16 && _Alignof(gm_t2cmv53p8kr8d) == 8 && offsetof(gm_t2cmv53p8kr8d, f0) == 0, "layout of `Trapping`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_trqfvmjtt4sij v1; } f1; } gm_t470aqkia5212;
_Static_assert(sizeof(gm_t5b1mch1fecuc) == 24 && _Alignof(gm_t5b1mch1fecuc) == 8 && offsetof(gm_t5b1mch1fecuc, f0) == 0 && offsetof(gm_t5b1mch1fecuc, f1) == 8, "layout of `u8![]const string`");
_Static_assert(sizeof(gm_t5uv522f0p612) == 24 && _Alignof(gm_t5uv522f0p612) == 8 && offsetof(gm_t5uv522f0p612, f0) == 0 && offsetof(gm_t5uv522f0p612, f1) == 8, "layout of `IoError![]u8`");
_Static_assert(sizeof(gm_t62ebbi2i5rkd) == 16 && _Alignof(gm_t62ebbi2i5rkd) == 8 && offsetof(gm_t62ebbi2i5rkd, f0) == 0 && offsetof(gm_t62ebbi2i5rkd, f1) == 8, "layout of `IoError!File`");
_Static_assert(sizeof(gm_t6did6ki92he6) == 24 && _Alignof(gm_t6did6ki92he6) == 8 && offsetof(gm_t6did6ki92he6, f0) == 0 && offsetof(gm_t6did6ki92he6, f1) == 16, "layout of `?Forked`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_ta606rss5bi4r) == 64 && _Alignof(gm_ta606rss5bi4r) == 8 && offsetof(gm_ta606rss5bi4r, f0) == 0 && offsetof(gm_ta606rss5bi4r, f1) == 8 && offsetof(gm_ta606rss5bi4r, f2) == 16 && offsetof(gm_ta606rss5bi4r, f3) == 24 && offsetof(gm_ta606rss5bi4r, f4) == 40 && offsetof(gm_ta606rss5bi4r, f5) == 56, "layout of `Target`");
typedef struct { void * f0; gm_trqfvmjtt4sij f1; gm_tk8ebsa8coi4p f2; gm_ta606rss5bi4r f3; } gm_taes8ijeapj5t;
_Static_assert(sizeof(gm_tdpsdtcbudbml) == 64 && _Alignof(gm_tdpsdtcbudbml) == 8 && offsetof(gm_tdpsdtcbudbml, f0) == 0 && offsetof(gm_tdpsdtcbudbml, f1) == 8 && offsetof(gm_tdpsdtcbudbml, f2) == 16 && offsetof(gm_tdpsdtcbudbml, f3) == 24 && offsetof(gm_tdpsdtcbudbml, f4) == 32 && offsetof(gm_tdpsdtcbudbml, f5) == 48 && offsetof(gm_tdpsdtcbudbml, f6) == 49 && offsetof(gm_tdpsdtcbudbml, f7) == 56, "layout of `Report`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_trqfvmjtt4sij f0; } gm_tin97tt4ud0s1;
_Static_assert(sizeof(gm_tk8ebsa8coi4p) == 32 && _Alignof(gm_tk8ebsa8coi4p) == 4 && offsetof(gm_tk8ebsa8coi4p, f0) == 0 && offsetof(gm_tk8ebsa8coi4p, f1) == 8 && offsetof(gm_tk8ebsa8coi4p, f2) == 16 && offsetof(gm_tk8ebsa8coi4p, f3) == 24, "layout of `Ambient`");
typedef struct { gm_th2lqbo77pvsc f0; gm_b16_8 f1; uint64_t f2; } gm_tp3p9lj444cp7;
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; } gm_tr8dvlu9ik4gj;
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; uint32_t f2; uint32_t f3; } gm_trog4c0r80oe0;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts1lka1v5g5ua) == 56 && _Alignof(gm_ts1lka1v5g5ua) == 8 && offsetof(gm_ts1lka1v5g5ua, f0) == 0 && offsetof(gm_ts1lka1v5g5ua, f1) == 16 && offsetof(gm_ts1lka1v5g5ua, f2) == 32 && offsetof(gm_ts1lka1v5g5ua, f3) == 48, "layout of `Toolchain`");
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; void * f2; gm_th2bqc58ss467 f3; gm_th2lqbo77pvsc f4; uint8_t f5; uint8_t f6; uint8_t p7[6]; gm_tf5srh4mp4b3i f7; gm_t6did6ki92he6 f8; uint64_t f9; uint64_t f10; gm_trqfvmjtt4sij f11; gm_t88rcucg1b7uk f12; gm_t88rcucg1b7uk f13; } gm_tsli1i0j8bcrr;
typedef struct { gm_ts1lka1v5g5ua f0; uint8_t f1; uint8_t pe[7]; } gm_ttfsv7cb524b2;
_Static_assert(sizeof(gm_ttln0d0hd70en) == 12 && _Alignof(gm_ttln0d0hd70en) == 4 && offsetof(gm_ttln0d0hd70en, f0) == 0 && offsetof(gm_ttln0d0hd70en, f1) == 4, "layout of `IoError!()`");
typedef struct { gm_t6j6smj7qoctu f0; gm_tin97tt4ud0s1 f1; gm_trqfvmjtt4sij f2; } gm_t31ebhnaiodh3;
typedef struct { gm_tp3p9lj444cp7 f0; uint8_t f1; uint8_t pe[7]; } gm_t33ki4t2edp58;
_Static_assert(sizeof(gm_t470aqkia5212) == 48 && _Alignof(gm_t470aqkia5212) == 8 && offsetof(gm_t470aqkia5212, f0) == 0 && offsetof(gm_t470aqkia5212, f1) == 8, "layout of `string!List(string)`");
_Static_assert(sizeof(gm_taes8ijeapj5t) == 144 && _Alignof(gm_taes8ijeapj5t) == 8 && offsetof(gm_taes8ijeapj5t, f0) == 0 && offsetof(gm_taes8ijeapj5t, f1) == 8 && offsetof(gm_taes8ijeapj5t, f2) == 48 && offsetof(gm_taes8ijeapj5t, f3) == 80, "layout of `Prog`");
typedef struct { gm_tr8dvlu9ik4gj f0; uint8_t f1; uint8_t pe[7]; } gm_tctputthhrk9k;
typedef struct { uint64_t f0; gm_trog4c0r80oe0 f1; } gm_ti61v4lvflqqm;
_Static_assert(sizeof(gm_tin97tt4ud0s1) == 40 && _Alignof(gm_tin97tt4ud0s1) == 8 && offsetof(gm_tin97tt4ud0s1, f0) == 0, "layout of `SourceMap`");
_Static_assert(sizeof(gm_tp3p9lj444cp7) == 48 && _Alignof(gm_tp3p9lj444cp7) == 8 && offsetof(gm_tp3p9lj444cp7, f0) == 0 && offsetof(gm_tp3p9lj444cp7, f1) == 24 && offsetof(gm_tp3p9lj444cp7, f2) == 40, "layout of `Finished`");
_Static_assert(sizeof(gm_tr8dvlu9ik4gj) == 120 && _Alignof(gm_tr8dvlu9ik4gj) == 8 && offsetof(gm_tr8dvlu9ik4gj, f0) == 0 && offsetof(gm_tr8dvlu9ik4gj, f1) == 40 && offsetof(gm_tr8dvlu9ik4gj, f2) == 80, "layout of `Extras`");
_Static_assert(sizeof(gm_trog4c0r80oe0) == 48 && _Alignof(gm_trog4c0r80oe0) == 8 && offsetof(gm_trog4c0r80oe0, f0) == 0 && offsetof(gm_trog4c0r80oe0, f1) == 16 && offsetof(gm_trog4c0r80oe0, f2) == 40 && offsetof(gm_trog4c0r80oe0, f3) == 44, "layout of `TestCase`");
_Static_assert(sizeof(gm_tsli1i0j8bcrr) == 184 && _Alignof(gm_tsli1i0j8bcrr) == 8 && offsetof(gm_tsli1i0j8bcrr, f0) == 0 && offsetof(gm_tsli1i0j8bcrr, f1) == 16 && offsetof(gm_tsli1i0j8bcrr, f2) == 24 && offsetof(gm_tsli1i0j8bcrr, f3) == 32 && offsetof(gm_tsli1i0j8bcrr, f4) == 48 && offsetof(gm_tsli1i0j8bcrr, f5) == 72 && offsetof(gm_tsli1i0j8bcrr, f6) == 73 && offsetof(gm_tsli1i0j8bcrr, f7) == 80 && offsetof(gm_tsli1i0j8bcrr, f8) == 96 && offsetof(gm_tsli1i0j8bcrr, f9) == 120 && offsetof(gm_tsli1i0j8bcrr, f10) == 128 && offsetof(gm_tsli1i0j8bcrr, f11) == 136 && offsetof(gm_tsli1i0j8bcrr, f12) == 176 && offsetof(gm_tsli1i0j8bcrr, f13) == 180, "layout of `Pool`");
_Static_assert(sizeof(gm_ttfsv7cb524b2) == 64 && _Alignof(gm_ttfsv7cb524b2) == 8 && offsetof(gm_ttfsv7cb524b2, f0) == 0 && offsetof(gm_ttfsv7cb524b2, f1) == 56, "layout of `?Toolchain`");
_Static_assert(sizeof(gm_t31ebhnaiodh3) == 112 && _Alignof(gm_t31ebhnaiodh3) == 8 && offsetof(gm_t31ebhnaiodh3, f0) == 0 && offsetof(gm_t31ebhnaiodh3, f1) == 32 && offsetof(gm_t31ebhnaiodh3, f2) == 72, "layout of `Cover`");
_Static_assert(sizeof(gm_t33ki4t2edp58) == 56 && _Alignof(gm_t33ki4t2edp58) == 8 && offsetof(gm_t33ki4t2edp58, f0) == 0 && offsetof(gm_t33ki4t2edp58, f1) == 48, "layout of `?Finished`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; uint8_t f2; uint8_t f3; gm_t9qkh0rsooc8d f4; uint8_t p5[3]; gm_th2lqbo77pvsc f5; uint8_t f6; uint8_t f7; uint8_t f8; uint8_t p9[5]; gm_b16_8 f9; uint8_t f10; uint8_t f11; uint8_t f12; uint8_t p13[5]; gm_tf5srh4mp4b3i f13; gm_th2lqbo77pvsc f14; uint8_t f15; uint8_t f16; uint8_t p17[6]; uint64_t f17; gm_th2bqc58ss467 f18; uint8_t f19; uint8_t f20; uint8_t p21[6]; gm_th2lqbo77pvsc f21; gm_th2lqbo77pvsc f22; uint8_t f23; uint8_t f24; uint8_t p25[6]; gm_th2lqbo77pvsc f25; uint8_t f26; uint8_t p27[7]; gm_tf5srh4mp4b3i f27; uint8_t f28; uint8_t p29[7]; gm_b16_8 f29; gm_b16_8 f30; gm_tctputthhrk9k f31; gm_th2lqbo77pvsc f32; gm_ta606rss5bi4r f33; gm_ttfsv7cb524b2 f34; gm_th2lqbo77pvsc f35; } gm_t4f862nh4dv5t;
_Static_assert(sizeof(gm_tctputthhrk9k) == 128 && _Alignof(gm_tctputthhrk9k) == 8 && offsetof(gm_tctputthhrk9k, f0) == 0 && offsetof(gm_tctputthhrk9k, f1) == 120, "layout of `?Extras`");
_Static_assert(sizeof(gm_ti61v4lvflqqm) == 56 && _Alignof(gm_ti61v4lvflqqm) == 8 && offsetof(gm_ti61v4lvflqqm, f0) == 0 && offsetof(gm_ti61v4lvflqqm, f1) == 8, "layout of `(usize, TestCase)`");
_Static_assert(sizeof(gm_t4f862nh4dv5t) == 592 && _Alignof(gm_t4f862nh4dv5t) == 8 && offsetof(gm_t4f862nh4dv5t, f0) == 0 && offsetof(gm_t4f862nh4dv5t, f1) == 1 && offsetof(gm_t4f862nh4dv5t, f2) == 2 && offsetof(gm_t4f862nh4dv5t, f3) == 3 && offsetof(gm_t4f862nh4dv5t, f4) == 4 && offsetof(gm_t4f862nh4dv5t, f5) == 8 && offsetof(gm_t4f862nh4dv5t, f6) == 32 && offsetof(gm_t4f862nh4dv5t, f7) == 33 && offsetof(gm_t4f862nh4dv5t, f8) == 34 && offsetof(gm_t4f862nh4dv5t, f9) == 40 && offsetof(gm_t4f862nh4dv5t, f10) == 56 && offsetof(gm_t4f862nh4dv5t, f11) == 57 && offsetof(gm_t4f862nh4dv5t, f12) == 58 && offsetof(gm_t4f862nh4dv5t, f13) == 64 && offsetof(gm_t4f862nh4dv5t, f14) == 80 && offsetof(gm_t4f862nh4dv5t, f15) == 104 && offsetof(gm_t4f862nh4dv5t, f16) == 105 && offsetof(gm_t4f862nh4dv5t, f17) == 112 && offsetof(gm_t4f862nh4dv5t, f18) == 120 && offsetof(gm_t4f862nh4dv5t, f19) == 136 && offsetof(gm_t4f862nh4dv5t, f20) == 137 && offsetof(gm_t4f862nh4dv5t, f21) == 144 && offsetof(gm_t4f862nh4dv5t, f22) == 168 && offsetof(gm_t4f862nh4dv5t, f23) == 192 && offsetof(gm_t4f862nh4dv5t, f24) == 193 && offsetof(gm_t4f862nh4dv5t, f25) == 200 && offsetof(gm_t4f862nh4dv5t, f26) == 224 && offsetof(gm_t4f862nh4dv5t, f27) == 232 && offsetof(gm_t4f862nh4dv5t, f28) == 248 && offsetof(gm_t4f862nh4dv5t, f29) == 256 && offsetof(gm_t4f862nh4dv5t, f30) == 272 && offsetof(gm_t4f862nh4dv5t, f31) == 288 && offsetof(gm_t4f862nh4dv5t, f32) == 416 && offsetof(gm_t4f862nh4dv5t, f33) == 440 && offsetof(gm_t4f862nh4dv5t, f34) == 504 && offsetof(gm_t4f862nh4dv5t, f35) == 568, "layout of `Options`");
typedef struct { void * f0; gm_b16_8 f1; gm_t4f862nh4dv5t f2; gm_b16_8 f3; } gm_tmmvkmmmc5na7;
_Static_assert(sizeof(gm_tmmvkmmmc5na7) == 632 && _Alignof(gm_tmmvkmmmc5na7) == 8 && offsetof(gm_tmmvkmmmc5na7, f0) == 0 && offsetof(gm_tmmvkmmmc5na7, f1) == 8 && offsetof(gm_tmmvkmmmc5na7, f2) == 24 && offsetof(gm_tmmvkmmmc5na7, f3) == 616, "layout of `InProcess`");
struct gm_fr_add_counts_hprtdd9 {
    gm_frame h;
    void * l0; /* counts */
    uint64_t l2; /* i */
    gm_b0_1 ret;
    gm_b0_1 w0;
};
struct gm_fr_ask_fork_fsiu08u {
    gm_frame h;
    gm_tcva7d32r7rjb ret;
};
struct gm_fr_broadcast_bfak2oh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_build_tests_mmafq15 {
    gm_frame h;
    gm_t4f862nh4dv5t l1; /* opts */
    gm_trqfvmjtt4sij l6; /* runner */
    gm_trqfvmjtt4sij l7; /* cmd */
    gm_t5b1mch1fecuc ret;
};
struct gm_fr_cleanup_alloc_6ctj98l {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_condvar_rp5e3qr {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_contains_gkki4kq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_cover_file_bhhubi9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_73v4ttb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_iv39hj3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_j0iglrj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_n0agqu3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_otc7v7a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_of_si4ihfm {
    gm_frame h;
    gm_trog4c0r80oe0 l1; /* c */
    uint32_t ret;
};
struct gm_fr_extend_7hs67uj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_vogsd72 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fork_test_2u613h7 {
    gm_frame h;
    gm_tcva7d32r7rjb ret;
};
struct gm_fr_format_map1fa6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_heap_allocator_gihki37 {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_join_r8j2dp1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_launch_h699ulv {
    gm_frame h;
    gm_tp3p9lj444cp7 ret;
};
struct gm_fr_list_1qnmubu {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_5dhgg4i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7vplt15 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_86kk1bu {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_fsi5en1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mutex_t7if00c {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_natively_smocg9v {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_6ct7n6b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_s4q134v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_snfdb36 {
    gm_frame h;
    gm_t33ki4t2edp58 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_ucgmlo2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_gfp647l {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_skbsn8n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_vm8t3ct {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_run_6mplkoc {
    gm_frame h;
    gm_t4f862nh4dv5t l2; /* opts */
    gm_trqfvmjtt4sij l5; /* chosen */
    gm_trog4c0r80oe0 l9; /* c */
    gm_tdpsdtcbudbml l12; /* report */
    gm_t31ebhnaiodh3 l15; /* cover */
    uint8_t ret;
};
struct gm_fr_run_all_fj42v4f {
    gm_frame h;
    gm_trqfvmjtt4sij l11; /* threads */
    gm_tsli1i0j8bcrr l12; /* pool */
    gm_tp3p9lj444cp7 l29; /* f */
    gm_b0_1 ret;
};
struct gm_fr_run_interp_tests_hdiaknr {
    gm_frame h;
    gm_t4f862nh4dv5t l2; /* opts */
    gm_trqfvmjtt4sij l8; /* cmd */
    gm_trqfvmjtt4sij l10; /* roots */
    gm_tmmvkmmmc5na7 l14; /* ip */
    gm_trqfvmjtt4sij l15; /* native */
    gm_trqfvmjtt4sij l16; /* at */
    gm_taes8ijeapj5t l17; /* p */
    gm_tpbv7nqggnvqr l21; /* buf */
    gm_tk5oh6c9vhlab ret;
    gm_b0_1 w2;
};
struct gm_fr_run_native_ije4jng {
    gm_frame h;
    gm_t4f862nh4dv5t l1; /* opts */
    gm_trqfvmjtt4sij l7; /* entries */
    gm_tpbv7nqggnvqr l11; /* buf */
    gm_trqfvmjtt4sij l14; /* roots */
    gm_tk5oh6c9vhlab ret;
    gm_b0_1 w1;
};
struct gm_fr_selected_8kh2cc4 {
    gm_frame h;
    gm_trog4c0r80oe0 l0; /* t */
    uint8_t ret;
};
struct gm_fr_system_io_mcjcl9m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_system_output_eg72lom {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_trapping_6oah7tu {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_unlock_9f1vcl6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_wait_k1r8nlm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_worker_s2irjfh {
    gm_frame h;
    gm_tp3p9lj444cp7 l3; /* f */
    gm_b0_1 ret;
    gm_b0_1 w0;
};
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_counts_hprtdd9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_counts_hprtdd9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_cs7g99776jhl5b gm_f_ask_fork_fsiu08u(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_broadcast_bfak2oh(void * a0);
__attribute__((aligned(4))) void gm_f_build_tests_mmafq15(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_build_tests_mmafq15_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l_sso7d0d(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_collect_rp6p3ji(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0, gm_b16_8 a1, uint64_t a2, gm_th2bqc58ss467 a3);
__attribute__((aligned(4))) void gm_f_collect_rp6p3ji_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0, gm_b16_8 a1, uint64_t a2, gm_th2bqc58ss467 a3);
__attribute__((aligned(4))) uint8_t gm_f_compile_entries_l9qlniu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2, gm_b16_8 a3, const void * a4);
__attribute__((aligned(4))) uint8_t gm_f_compile_entries_l9qlniu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2, gm_b16_8 a3, const void * a4);
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_condvar_rp5e3qr(void);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_cover_file_bhhubi9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_cover_file_bhhubi9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_coverage_report_hrhbf22(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, const void * a4);
__attribute__((aligned(4))) uint8_t gm_f_coverage_report_hrhbf22_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, const void * a4);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_iv39hj3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j0iglrj(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n0agqu3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_otc7v7a(void);
inline __attribute__((aligned(4))) uint32_t gm_f_entry_of_si4ihfm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_entry_of_si4ihfm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) uint32_t gm_f_entry_point_n2gu79u(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_entry_point_n2gu79u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_executable_lr5dqch(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_executable_lr5dqch_sso7d0d(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_finish_2t60fs7(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_finish_2t60fs7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_tcva7d32r7rjb gm_f_fork_test_2u613h7(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_tcva7d32r7rjb gm_f_fork_test_2u613h7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_map1fa6(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_map1fa6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_heap_allocator_gihki37(void);
__attribute__((aligned(4))) void gm_f_instrument_mk8clvl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_instrument_mk8clvl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_join_r8j2dp1(gm_csfq64m1m1rt6m a0);
__attribute__((aligned(4))) void gm_f_launch_h699ulv(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_t9qkh0rsooc8d a1, void * a2, const void * a3, uint64_t a4, gm_th2bqc58ss467 a5, const void * a6);
__attribute__((aligned(4))) void gm_f_launch_h699ulv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_t9qkh0rsooc8d a1, void * a2, const void * a3, uint64_t a4, gm_th2bqc58ss467 a5, const void * a6);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s0mjh2k(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_sp8l9ko(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_list_1qnmubu(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_1qnmubu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7vplt15(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7vplt15_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_86kk1bu(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_86kk1bu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fsi5en1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fsi5en1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_lock_u5lks01(void * a0);
__attribute__((aligned(4))) void gm_f_make_temp_dir_vi8f88d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_mutex_t7if00c(void);
__attribute__((aligned(4))) gm_b16_8 gm_f_native_exe_name_rqchv3n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_native_exe_name_rqchv3n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_natively_smocg9v(void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_needs_native_kvptfrn(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_needs_native_kvptfrn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_prepare_codegen_4hnlio1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_prepare_codegen_4hnlio1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_prog_dsf83jn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_prog_dsf83jn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_6ct7n6b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tm98ap4112hee a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_6ct7n6b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tm98ap4112hee a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s4q134v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tf5srh4mp4b3i a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s4q134v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tf5srh4mp4b3i a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_snfdb36(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_snfdb36_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_read_all_r9rh9qd(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_read_all_r9rh9qd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_record_abrqivi(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_record_abrqivi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gfp647l(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gfp647l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_skbsn8n(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_skbsn8n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vm8t3ct(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vm8t3ct_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_all_h0k1qkh_sb9n84p(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_run_6mplkoc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_run_6mplkoc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_run_all_fj42v4f(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_t9qkh0rsooc8d a1, void * a2, void * a3, gm_b16_8 a4, gm_b16_8 a5, uint64_t a6, gm_th2bqc58ss467 a7, const void * a8, void * a9);
__attribute__((aligned(4))) gm_b0_1 gm_f_run_all_fj42v4f_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_t9qkh0rsooc8d a1, void * a2, void * a3, gm_b16_8 a4, gm_b16_8 a5, uint64_t a6, gm_th2bqc58ss467 a7, const void * a8, void * a9);
__attribute__((aligned(4))) void gm_f_run_exe_4182ncf(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_t9qkh0rsooc8d a1, uint64_t a2, gm_th2bqc58ss467 a3, const void * a4);
__attribute__((aligned(4))) void gm_f_run_exe_4182ncf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_t9qkh0rsooc8d a1, uint64_t a2, gm_th2bqc58ss467 a3, const void * a4);
__attribute__((aligned(4))) uint8_t gm_f_run_interp_entry_ssof80s(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, const void * a3);
__attribute__((aligned(4))) uint8_t gm_f_run_interp_entry_ssof80s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, const void * a3);
__attribute__((aligned(4))) gm_tk5oh6c9vhlab gm_f_run_interp_tests_hdiaknr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_b16_8 a3, gm_b16_8 a4, uint8_t a5, void * a6);
__attribute__((aligned(4))) gm_tk5oh6c9vhlab gm_f_run_interp_tests_hdiaknr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_b16_8 a3, gm_b16_8 a4, uint8_t a5, void * a6);
__attribute__((aligned(4))) gm_tk5oh6c9vhlab gm_f_run_native_ije4jng(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, gm_b16_8 a3, uint8_t a4, void * a5, void * a6);
__attribute__((aligned(4))) gm_tk5oh6c9vhlab gm_f_run_native_ije4jng_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, gm_b16_8 a3, uint8_t a4, void * a5, void * a6);
__attribute__((aligned(4))) void gm_f_runner_for_79o4h4m(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_runner_for_79o4h4m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_scope_4n0q0tq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_scope_4n0q0tq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_selected_8kh2cc4(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_selected_8kh2cc4_c(gm_trog4c0r80oe0 a0, gm_th2lqbo77pvsc a1);
__attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_spawn_534m93a(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_system_io_mcjcl9m(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_system_output_eg72lom(void);
__attribute__((aligned(4))) gm_b16_8 gm_f_temp_dir_i6apmsd(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_cssufuop7ld70p gm_f_trapping_6oah7tu(gm_cs6mnftt383dnt a0);
inline __attribute__((aligned(4))) void gm_f_unlock_9f1vcl6(void * a0);
inline __attribute__((aligned(4))) void gm_f_wait_k1r8nlm(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_worker_s2irjfh(void * a0);
GM_NOINLINE bool gm_pf454qfrpt6r(gm_node *cx, const void *d, uintptr_t n, const char *file, uint32_t line, uint32_t col);
GM_NOINLINE bool gm_pfu8dq5bikbh(gm_node *cx, const gm_type *d, const void *v, const char *file, uint32_t line, uint32_t col);
extern void gm_x_gm_proc_fork_exit_56sg32t(int32_t) __asm__(GM_SYM("gm_proc_fork_exit"));
extern int64_t gm_x_gm_proc_fork_r9j93dc(void) __asm__(GM_SYM("gm_proc_fork"));
extern const void *const gm_cgd1khc5sal[4] __attribute__((aligned(8)));
extern void *const gm_hd3vv13rje3f[];
extern void *const gm_hd48fi57divu[];
extern void *const gm_hd8ateehvhnf[];
extern void *const gm_hdc8vom6of5j[];
extern void *const gm_hddfeetqn95b[];
extern void *const gm_hdg94u71fodk[];
extern void *const gm_hdgeou7r8me4[];
extern void *const gm_hdi89od33hkv[];
extern void *const gm_hdiro1akhbi4[];
extern void *const gm_hdu50j4i95ke[];
extern void *const gm_hlqm5bbp9520[];
extern void *const gm_hlqm5bbp9520_sso7d0d[];
extern const uint8_t gm_s06m3met1mb9v[3];
extern const uint8_t gm_s5lqhiu2bn6of[8];
extern const uint8_t gm_s63emi69ethib[50];
extern const uint8_t gm_s79el5a3kii78[12];
extern const uint8_t gm_sb49lg0fssjs7[19];
extern const uint8_t gm_sbqjqj9ajcalm[80];
extern const uint8_t gm_sdv4asmg9feh5[12];
extern const uint8_t gm_shg1pn1r3sjgi[13];
extern const uint8_t gm_sjbhqu0o8ebub[6];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_soka1k58t5da3[16];
extern const uint8_t gm_sq0r7ud0kv45f[8];
extern const uint8_t gm_sql5f30410gqn[20];
extern const char gm_src3d0v42kavhv7[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcrq1gl2e1lsg5[];
extern const uint8_t gm_sru5s20jprgc9[12];
extern const uint8_t gm_svaibtfuu0gf2[48];
extern const gm_tmpl gm_tpl2egb012obd94;
extern const gm_type gm_ty6groq37ram;
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_counts_hprtdd9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_counts_hprtdd9 F;
    gm_b16_8 gm_l1; /* text */
    gm_b16_8 gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = ((uint64_t)0ULL);
    gm_b16_8 t3 = gm_l1;
    gm_l3 = t3;
    {
        gm_node wn4 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlqm5bbp9520, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t7 = gm_l3;
        gm_b0_1 t8 = gm_f_lines_9uns0k2_s0mjh2k((void *)NULL, (&wn4), NULL, t7);
        if (gm_unw.kind) {
            goto gm_ll6;
        }
    }
    goto gm_ls9;
gm_ll6:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we5; }
    goto gm_lad;
gm_ls9:;
gm_lb1:;
we5:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_counts_hprtdd9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_counts_hprtdd9 F;
    gm_b16_8 gm_l1; /* text */
    gm_b16_8 gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = ((uint64_t)0ULL);
    gm_b16_8 t3 = gm_l1;
    gm_l3 = t3;
    {
        gm_node wn4 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlqm5bbp9520_sso7d0d, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t7 = gm_l3;
        gm_b0_1 t8 = gm_f_lines_9uns0k2_sp8l9ko((void *)NULL, (&wn4), NULL, t7);
        if (gm_unw.kind) {
            goto gm_ll6;
        }
    }
    goto gm_ls9;
gm_ll6:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we5; }
    goto gm_lad;
gm_ls9:;
gm_lb1:;
we5:;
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
inline __attribute__((aligned(4))) void gm_f_broadcast_bfak2oh(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_broadcast_bfak2oh F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 53u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)t2);
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)2ULL));
    uint32_t t5 = __atomic_fetch_add(((uint32_t *)t3), ((uint32_t)1ULL), gm_ord[GM_LD(uint8_t, ((uint8_t *)&t4))]);
    void * t6 = gm_l0;
    void * t7 = (void *)((uint8_t *)t6);
    int64_t t8 = gm_futex_wake(t7, ((uint32_t)4294967295ULL));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_cleanup_alloc_6ctj98l F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_node *pn2 = gm_find(cx, 587034433);
    if (!pn2) gm_trap("no handler installed for effect `Alloc`", gm_srcf5u59b6eh8ac, 60, 70);
    gm_t3mf58gv9kf3n t3;
    t3 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn2->clauses[0])(pn2->env, pn2->hctx, pn2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t2cmv53p8kr8d t4;
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t4 + 0), t3);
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
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l_sso7d0d(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_cleanup_alloc_6ctj98l F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t3mf58gv9kf3n t2 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    gm_t2cmv53p8kr8d t3;
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t3 + 0), t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_condvar_rp5e3qr(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_condvar_rp5e3qr F;
    GM_STACK_CHECK_SHALLOW(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t88rcucg1b7uk t2;
    GM_ST(uint32_t, ((uint8_t *)&t2 + 0), ((uint32_t)0ULL));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
gm_fprop:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_cover_file_bhhubi9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_cover_file_bhhubi9 F;
    gm_b16_8 gm_l0; /* dir */
    uint64_t gm_l1; /* j */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_t4ce0jd3tdro4 t4;
    GM_ST(uint64_t, ((uint8_t *)&t4 + 0), t3);
    gm_b16_8 t5 = gm_f_format_map1fa6((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b16_8 t7 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t2, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_cover_file_bhhubi9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_cover_file_bhhubi9 F;
    gm_b16_8 gm_l0; /* dir */
    uint64_t gm_l1; /* j */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_t4ce0jd3tdro4 t4;
    GM_ST(uint64_t, ((uint8_t *)&t4 + 0), t3);
    gm_b16_8 t5 = gm_f_format_map1fa6_sso7d0d((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b16_8 t7 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t2, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_iv39hj3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_iv39hj3 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j0iglrj(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_j0iglrj F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n0agqu3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_n0agqu3 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_otc7v7a(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_otc7v7a F;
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
inline __attribute__((aligned(4))) uint32_t gm_f_entry_of_si4ihfm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2) {
    struct gm_fr_entry_of_si4ihfm F;
    void * gm_l0; /* s */
    uint8_t gm_l2; /* bench */
    GM_STACK_CHECK(&F, 46u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    uint32_t gm_l3;
    uint8_t t2 = gm_l2;
    if (t2) {
        void * t3 = gm_l0;
        uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 40));
        uint32_t t5 = gm_f_entry_point_n2gu79u((void *)NULL, cx, NULL, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t5;
    } else {
        uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 40));
        gm_l3 = t6;
    }
    uint32_t t7 = gm_l3;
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
inline __attribute__((aligned(4))) uint32_t gm_f_entry_of_si4ihfm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2) {
    struct gm_fr_entry_of_si4ihfm F;
    void * gm_l0; /* s */
    uint8_t gm_l2; /* bench */
    GM_STACK_CHECK(&F, 46u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    uint32_t gm_l3;
    uint8_t t2 = gm_l2;
    if (t2) {
        void * t3 = gm_l0;
        uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 40));
        uint32_t t5 = gm_f_entry_point_n2gu79u_sso7d0d((void *)NULL, cx, NULL, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t5;
    } else {
        uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 40));
        gm_l3 = t6;
    }
    uint32_t t7 = gm_l3;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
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
        gm_b0_1 t16 = gm_f_regrow_2onqfca((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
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
        gm_b0_1 t16 = gm_f_regrow_2onqfca_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_vogsd72 F;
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
        gm_b0_1 t16 = gm_f_regrow_0jmnnpk((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 16);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_vogsd72 F;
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
        gm_b0_1 t16 = gm_f_regrow_0jmnnpk_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 16);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_map1fa6(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_map1fa6 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sru5s20jprgc9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2egb012obd94), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_map1fa6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_map1fa6 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sru5s20jprgc9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2egb012obd94), t3);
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
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_heap_allocator_gihki37(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_heap_allocator_gihki37 F;
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t2 = (void *)((uint8_t *)gm_cgd1khc5sal);
    void * t3 = (void *)((uint8_t *)gm_cgd1khc5sal);
    gm_t3mf58gv9kf3n t4;
    GM_ST(void *, ((uint8_t *)&t4 + 0), t2);
    GM_ST(void *, ((uint8_t *)&t4 + 8), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
gm_fprop:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
}
inline __attribute__((aligned(4))) void gm_f_join_r8j2dp1(gm_csfq64m1m1rt6m a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_join_r8j2dp1 F;
    gm_tm98ap4112hee gm_l0; /* t */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_tm98ap4112hee, a0);
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l0));
    int64_t t3 = gm_thread_join(t2);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_1qnmubu(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1qnmubu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_n0agqu3();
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
inline __attribute__((aligned(4))) void gm_f_list_1qnmubu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1qnmubu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_n0agqu3();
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
inline __attribute__((aligned(4))) void gm_f_list_7vplt15(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7vplt15 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_iv39hj3();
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
inline __attribute__((aligned(4))) void gm_f_list_7vplt15_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7vplt15 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_iv39hj3();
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
inline __attribute__((aligned(4))) void gm_f_list_86kk1bu(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_86kk1bu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_j0iglrj();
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
inline __attribute__((aligned(4))) void gm_f_list_86kk1bu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_86kk1bu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_j0iglrj();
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
inline __attribute__((aligned(4))) void gm_f_list_fsi5en1(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fsi5en1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_otc7v7a();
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
inline __attribute__((aligned(4))) void gm_f_list_fsi5en1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fsi5en1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_otc7v7a();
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
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_mutex_t7if00c(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mutex_t7if00c F;
    GM_STACK_CHECK_SHALLOW(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t88rcucg1b7uk t2;
    GM_ST(uint32_t, ((uint8_t *)&t2 + 0), ((uint32_t)0ULL));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
gm_fprop:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
}
inline __attribute__((aligned(4))) uint8_t gm_f_natively_smocg9v(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_natively_smocg9v F;
    void * gm_l0; /* fallback */
    uint64_t gm_l1; /* j */
    void * gm_l2; /* fb */
    GM_STACK_CHECK_SHALLOW(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    uint8_t t5 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l0)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, ((uint8_t *)&gm_l0));
        gm_l2 = t6;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t7 = gm_l2;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 16));
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 16) + 8));
    uint64_t t10 = gm_l1;
    if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcrq1gl2e1lsg5, 233, 5);
    {
        {
            uint8_t t11 = (uint8_t)(((((uint8_t *)t8) + (uintptr_t)t10 * 16))[8] != 0);
            if (t11) {
                goto gm_lb2;
            }
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 233, 5);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_6ct7n6b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tm98ap4112hee a1) {
    struct gm_fr_push_6ct7n6b F;
    void * gm_l0; /* l */
    gm_tm98ap4112hee gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_iv39hj3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_skbsn8n((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tm98ap4112hee t15 = gm_l1;
    GM_ST(gm_tm98ap4112hee, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_6ct7n6b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tm98ap4112hee a1) {
    struct gm_fr_push_6ct7n6b F;
    void * gm_l0; /* l */
    gm_tm98ap4112hee gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_iv39hj3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_skbsn8n_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tm98ap4112hee t15 = gm_l1;
    GM_ST(gm_tm98ap4112hee, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s4q134v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tf5srh4mp4b3i a1) {
    struct gm_fr_push_s4q134v F;
    void * gm_l0; /* l */
    gm_tf5srh4mp4b3i gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_otc7v7a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vm8t3ct((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tf5srh4mp4b3i t15 = gm_l1;
    GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s4q134v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tf5srh4mp4b3i a1) {
    struct gm_fr_push_s4q134v F;
    void * gm_l0; /* l */
    gm_tf5srh4mp4b3i gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_otc7v7a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vm8t3ct_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tf5srh4mp4b3i t15 = gm_l1;
    GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_snfdb36(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_snfdb36 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j0iglrj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_gfp647l((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_snfdb36_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_snfdb36 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j0iglrj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_gfp647l_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gfp647l(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_gfp647l F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gfp647l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_gfp647l F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_skbsn8n(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_skbsn8n F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_skbsn8n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_skbsn8n F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vm8t3ct(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vm8t3ct F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vm8t3ct_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vm8t3ct F;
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
inline __attribute__((aligned(4))) uint8_t gm_f_selected_8kh2cc4(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_selected_8kh2cc4 F;
    gm_th2lqbo77pvsc gm_l1; /* filter */
    gm_b16_8 gm_l2; /* f */
    gm_b16_8 gm_l3; /* m */
    GM_STACK_CHECK(&F, 158u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = (uint8_t)((((uint8_t *)a1))[16] != 0);
    if (t2) {
        gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_l2 = t3;
    } else {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)a0));
    gm_b16_8 t5 = gm_l2;
    uint8_t t6 = gm_f_contains_gkki4kq(t4, t5);
    if (t6) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    uint8_t t7 = (uint8_t)(((((uint8_t *)a0) + 16))[16] != 0);
    if (t7) {
        gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 16));
        gm_l3 = t8;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t9 = gm_l3;
    gm_b16_8 t10 = gm_l2;
    uint8_t t11 = gm_f_contains_gkki4kq(t9, t10);
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_system_io_mcjcl9m(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_system_io_mcjcl9m F;
    GM_STACK_CHECK_SHALLOW(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_system_output_eg72lom(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_system_output_eg72lom F;
    GM_STACK_CHECK_SHALLOW(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_cssufuop7ld70p gm_f_trapping_6oah7tu(gm_cs6mnftt383dnt a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trapping_6oah7tu F;
    gm_t3mf58gv9kf3n gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_t3mf58gv9kf3n, a0);
    gm_t3mf58gv9kf3n t2 = gm_l0;
    gm_t2cmv53p8kr8d t3;
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t3 + 0), t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cssufuop7ld70p, F.ret);
gm_fprop:
    return GM_CONV(gm_cssufuop7ld70p, F.ret);
}
inline __attribute__((aligned(4))) void gm_f_unlock_9f1vcl6(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unlock_9f1vcl6 F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 54u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)t2);
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)2ULL));
    uint32_t t5 = __atomic_exchange_n(((uint32_t *)t3), ((uint32_t)0ULL), gm_ord[GM_LD(uint8_t, ((uint8_t *)&t4))]);
    uint8_t t6 = ((t5 == ((uint32_t)2ULL)));
    if (t6) {
        void * t7 = gm_l0;
        void * t8 = (void *)((uint8_t *)t7);
        int64_t t9 = gm_futex_wake(t8, ((uint32_t)1ULL));
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_wait_k1r8nlm(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_wait_k1r8nlm F;
    void * gm_l0; /* c */
    void * gm_l1; /* m */
    uint32_t gm_l2; /* seen */
    GM_STACK_CHECK(&F, 85u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)t2);
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)1ULL));
    uint32_t t5 = __atomic_load_n(((uint32_t *)t3), gm_ord[GM_LD(uint8_t, ((uint8_t *)&t4))]);
    gm_l2 = t5;
    void * t6 = gm_l1;
    gm_f_unlock_9f1vcl6(t6);
    void * t7 = gm_l0;
    void * t8 = (void *)((uint8_t *)t7);
    uint32_t t9 = gm_l2;
    int64_t t10 = gm_futex_wait(t8, t9, ((int64_t)-1LL));
    void * t11 = gm_l1;
    gm_f_lock_u5lks01(t11);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_cs7g99776jhl5b gm_f_ask_fork_fsiu08u(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ask_fork_fsiu08u F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* j */
    gm_tcva7d32r7rjb gm_l2; /* f */
    GM_STACK_CHECK(&F, 333u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 176);
    gm_f_lock_u5lks01(t12);
    {
        for (;;) {
            void * t13 = gm_l0;
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + 73));
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = gm_l0;
                void * t16 = (void *)(((uint8_t *)t15) + 180);
                void * t17 = gm_l0;
                void * t18 = (void *)(((uint8_t *)t17) + 176);
                gm_f_wait_k1r8nlm(t16, t18);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t19 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t19) + 73), ((uint8_t)1));
    void * t20 = gm_l0;
    uint64_t t21 = gm_l1;
    gm_tf5srh4mp4b3i t22;
    GM_ST(uint8_t, (uint8_t *)&t22 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t22 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t22 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t22), t21);
    ((uint8_t *)&t22)[8] = 1;
    GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t20) + 80), t22);
    void * t23 = gm_l0;
    void * t24 = (void *)(((uint8_t *)t23) + 180);
    gm_f_broadcast_bfak2oh(t24);
    {
        for (;;) {
            void * t25 = gm_l0;
            {
                {
                    uint8_t t26 = (uint8_t)(((((uint8_t *)t25) + 96))[16] != 0);
                    if (t26) {
                        goto gm_lb8;
                    }
                    gm_l3 = ((uint8_t)1);
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    gm_l3 = ((uint8_t)0);
                    goto gm_lb7;
                }
gm_lb9:;
                gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 364, 11);
            }
gm_lb7:;
            uint8_t t27 = gm_l3;
            if (!t27) {
                goto gm_lb4;
            }
            {
                void * t28 = gm_l0;
                void * t29 = (void *)(((uint8_t *)t28) + 180);
                void * t30 = gm_l0;
                void * t31 = (void *)(((uint8_t *)t30) + 176);
                gm_f_wait_k1r8nlm(t29, t31);
            }
gm_lb6:;
        }
    }
gm_lb4:;
    void * t32 = gm_l0;
    uint8_t t33 = (uint8_t)(((((uint8_t *)t32) + 96))[16] != 0);
    if (t33) {
        gm_tcva7d32r7rjb t34 = GM_LD(gm_tcva7d32r7rjb, (((uint8_t *)t32) + 96));
        gm_l2 = t34;
    } else {
        gm_trap("reached `@unreachable()`", gm_srcrq1gl2e1lsg5, 365, 27);
    }
    void * t35 = gm_l0;
    gm_t6did6ki92he6 t36;
    memset(&t36, 0, sizeof t36);
    GM_ST(gm_t6did6ki92he6, (((uint8_t *)t35) + 96), t36);
    void * t37 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t37) + 73), ((uint8_t)0));
    void * t38 = gm_l0;
    void * t39 = (void *)(((uint8_t *)t38) + 180);
    gm_f_broadcast_bfak2oh(t39);
    void * t40 = gm_l0;
    void * t41 = (void *)(((uint8_t *)t40) + 176);
    gm_f_unlock_9f1vcl6(t41);
    gm_tcva7d32r7rjb t42 = gm_l2;
    F.ret = t42;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cs7g99776jhl5b, F.ret);
gm_fprop:
    return GM_CONV(gm_cs7g99776jhl5b, F.ret);
}
inline __attribute__((aligned(4))) void gm_f_build_tests_mmafq15(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_build_tests_mmafq15 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l2; /* entries */
    gm_b16_8 gm_l3; /* dir */
    gm_b16_8 gm_l4; /* exe */
    gm_b16_8 gm_l5; /* e */
    GM_STACK_CHECK(&F, 419u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t470aqkia5212 gm_l8;
    gm_b16_8 t2 = gm_l3;
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sjbhqu0o8ebub));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b16_8 t5 = gm_f_native_exe_name_rqchv3n((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t2, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t6;
    {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l2;
        gm_b16_8 t9 = gm_l4;
        uint8_t t10 = gm_f_compile_entries_l9qlniu((void *)NULL, cx, NULL, t7, t8, ((uint8_t)1), t9, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t11 = (uint8_t)!t10;
        if (t11) {
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 16, 0);
            ((uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out))[0] = 1;
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 8), ((uint8_t)1ULL));
            goto gm_fdone;
        }
    }
    {
        gm_b16_8 t12 = gm_l4;
        gm_f_runner_for_79o4h4m((void *)&gm_l8, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t13) {
        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l8) + 8), 40);
    } else {
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
        gm_l5 = t14;
        gm_b16_8 t15 = gm_l5;
        if (gm_pf454qfrpt6r(cx, gm_s5lqhiu2bn6of, 7, gm_srcrq1gl2e1lsg5, 147, 9)) {
            goto gm_lad;
        }
        if ((GM_LD(uintptr_t, ((uint8_t *)&t15) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t15)), GM_LD(uintptr_t, ((uint8_t *)&t15) + 8), gm_srcrq1gl2e1lsg5, 147, 9))) {
            goto gm_lad;
        }
        if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcrq1gl2e1lsg5, 147, 9)) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out))[0] = 1;
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 8), ((uint8_t)2ULL));
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_epvducg((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t16;
    }
    void * t17 = (void *)((uint8_t *)&F.l7);
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
    gm_b0_1 t20 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t17, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t21 = (void *)((uint8_t *)&F.l7);
    gm_b16_8 t22 = gm_l4;
    gm_b0_1 t23 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 8), t25);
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
inline __attribute__((aligned(4))) void gm_f_build_tests_mmafq15_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_build_tests_mmafq15 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l2; /* entries */
    gm_b16_8 gm_l3; /* dir */
    gm_b16_8 gm_l4; /* exe */
    gm_b16_8 gm_l5; /* e */
    GM_STACK_CHECK(&F, 419u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t470aqkia5212 gm_l8;
    gm_b16_8 t2 = gm_l3;
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sjbhqu0o8ebub));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b16_8 t5 = gm_f_native_exe_name_rqchv3n_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t2, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t6;
    {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l2;
        gm_b16_8 t9 = gm_l4;
        uint8_t t10 = gm_f_compile_entries_l9qlniu_sso7d0d((void *)NULL, cx, NULL, t7, t8, ((uint8_t)1), t9, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t11 = (uint8_t)!t10;
        if (t11) {
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 16, 0);
            ((uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out))[0] = 1;
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 8), ((uint8_t)1ULL));
            goto gm_fdone;
        }
    }
    {
        gm_b16_8 t12 = gm_l4;
        gm_f_runner_for_79o4h4m_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t13) {
        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l8) + 8), 40);
    } else {
        gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
        gm_l5 = t14;
        gm_b16_8 t15 = gm_l5;
        if (gm_pf454qfrpt6r(cx, gm_s5lqhiu2bn6of, 7, gm_srcrq1gl2e1lsg5, 147, 9)) {
            goto gm_lad;
        }
        if ((GM_LD(uintptr_t, ((uint8_t *)&t15) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t15)), GM_LD(uintptr_t, ((uint8_t *)&t15) + 8), gm_srcrq1gl2e1lsg5, 147, 9))) {
            goto gm_lad;
        }
        if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcrq1gl2e1lsg5, 147, 9)) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out))[0] = 1;
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 8), ((uint8_t)2ULL));
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_epvducg_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t16;
    }
    void * t17 = (void *)((uint8_t *)&F.l7);
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
    gm_b0_1 t20 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t17, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t21 = (void *)((uint8_t *)&F.l7);
    gm_b16_8 t22 = gm_l4;
    gm_b0_1 t23 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5b1mch1fecuc *)gm_out) + 8), t25);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_cover_file_bhhubi9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_cover_file_bhhubi9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
extern __attribute__((aligned(4))) uint32_t gm_f_entry_of_si4ihfm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
extern __attribute__((aligned(4))) uint32_t gm_f_entry_of_si4ihfm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_tcva7d32r7rjb gm_f_fork_test_2u613h7(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_fork_test_2u613h7 F;
    void * gm_l0; /* ip */
    uint64_t gm_l1; /* j */
    uint64_t gm_l2; /* started */
    int64_t gm_l3; /* h */
    uint8_t gm_l4; /* status */
    GM_STACK_CHECK(&F, 228u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t4ce0jd3tdro4 gm_l5;
    gm_node *pn2 = gm_find(cx, 1579066750);
    if (!pn2) gm_trap("no handler installed for effect `Clock`", gm_srcrq1gl2e1lsg5, 247, 16);
    gm_t4ce0jd3tdro4 t3;
    t3 = ((gm_t4ce0jd3tdro4 (*)(void *, gm_node *, gm_node *))pn2->clauses[0])(pn2->env, pn2->hctx, pn2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t3;
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_l2 = t4;
    int64_t t5 = gm_x_gm_proc_fork_r9j93dc();
    gm_l3 = t5;
    int64_t t6 = gm_l3;
    uint8_t t7 = (!(t6 == ((int64_t)0LL)));
    if (t7) {
        int64_t t8 = gm_l3;
        uint64_t t9 = gm_l2;
        gm_tcva7d32r7rjb t10;
        GM_ST(int64_t, ((uint8_t *)&t10 + 0), t8);
        GM_ST(uint64_t, ((uint8_t *)&t10 + 8), t9);
        F.ret = t10;
        goto gm_fret;
    }
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 616));
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 616) + 8));
    uint64_t t16 = gm_l1;
    if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcrq1gl2e1lsg5, 250, 45);
    uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)t14) + (uintptr_t)t16 * 4));
    void * t18 = gm_l0;
    gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t18) + 8));
    void * t20 = gm_l0;
    uint8_t t21 = gm_f_run_interp_entry_ssof80s((void *)NULL, cx, NULL, t12, t17, t19, &(*(gm_t4f862nh4dv5t *)(((uint8_t *)t20) + 24)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t21;
    uint8_t t22 = gm_l4;
    int32_t t23 = (int32_t)t22;
    gm_x_gm_proc_fork_exit_56sg32t(t23);
    gm_trap("reached `@unreachable()`", gm_srcrq1gl2e1lsg5, 252, 5);
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tcva7d32r7rjb gm_f_fork_test_2u613h7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_fork_test_2u613h7 F;
    void * gm_l0; /* ip */
    uint64_t gm_l1; /* j */
    uint64_t gm_l2; /* started */
    int64_t gm_l3; /* h */
    uint8_t gm_l4; /* status */
    GM_STACK_CHECK(&F, 228u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t4ce0jd3tdro4 gm_l5;
    gm_node *pn2 = gm_find(cx, 1579066750);
    if (!pn2) gm_trap("no handler installed for effect `Clock`", gm_srcrq1gl2e1lsg5, 247, 16);
    gm_t4ce0jd3tdro4 t3;
    t3 = ((gm_t4ce0jd3tdro4 (*)(void *, gm_node *, gm_node *))pn2->clauses[0])(pn2->env, pn2->hctx, pn2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t3;
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    gm_l2 = t4;
    int64_t t5 = gm_x_gm_proc_fork_r9j93dc();
    gm_l3 = t5;
    int64_t t6 = gm_l3;
    uint8_t t7 = (!(t6 == ((int64_t)0LL)));
    if (t7) {
        int64_t t8 = gm_l3;
        uint64_t t9 = gm_l2;
        gm_tcva7d32r7rjb t10;
        GM_ST(int64_t, ((uint8_t *)&t10 + 0), t8);
        GM_ST(uint64_t, ((uint8_t *)&t10 + 8), t9);
        F.ret = t10;
        goto gm_fret;
    }
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 616));
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 616) + 8));
    uint64_t t16 = gm_l1;
    if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcrq1gl2e1lsg5, 250, 45);
    uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)t14) + (uintptr_t)t16 * 4));
    void * t18 = gm_l0;
    gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t18) + 8));
    void * t20 = gm_l0;
    uint8_t t21 = gm_f_run_interp_entry_ssof80s_sso7d0d((void *)NULL, cx, NULL, t12, t17, t19, &(*(gm_t4f862nh4dv5t *)(((uint8_t *)t20) + 24)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t21;
    uint8_t t22 = gm_l4;
    int32_t t23 = (int32_t)t22;
    gm_x_gm_proc_fork_exit_56sg32t(t23);
    gm_trap("reached `@unreachable()`", gm_srcrq1gl2e1lsg5, 252, 5);
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_launch_h699ulv(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_t9qkh0rsooc8d a1, void * a2, const void * a3, uint64_t a4, gm_th2bqc58ss467 a5, const void * a6) {
    struct gm_fr_launch_h699ulv F;
    gm_b16_8 gm_l0; /* cmd */
    gm_t9qkh0rsooc8d gm_l1; /* selector */
    void * gm_l2; /* fallback */
    gm_t6did6ki92he6 gm_l3; /* forked */
    uint64_t gm_l4; /* j */
    gm_th2bqc58ss467 gm_l5; /* timeout */
    gm_th2lqbo77pvsc gm_l6; /* cover_dir */
    void * gm_l7; /* fb */
    uint64_t gm_l8; /* k */
    gm_tcva7d32r7rjb gm_l9; /* f */
    GM_STACK_CHECK(&F, 399u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&gm_l3, a3, sizeof gm_l3);
    gm_l4 = a4;
    gm_l5 = a5;
    memcpy(&gm_l6, a6, sizeof gm_l6);
    {
        {
            uint8_t t8 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = GM_LD(void *, ((uint8_t *)&gm_l2));
            gm_l7 = t9;
            {
                {
                    void * t10 = gm_l7;
                    void * t11 = GM_LD(void *, (((uint8_t *)t10) + 16));
                    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 16) + 8));
                    uint64_t t13 = gm_l4;
                    if ((uintptr_t)t13 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t13, t12, gm_srcrq1gl2e1lsg5, 222, 17);
                    uint8_t t14 = (uint8_t)(((((uint8_t *)t11) + (uintptr_t)t13 * 16))[8] != 0);
                    if (!t14) {
                        goto gm_lb4;
                    }
                    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t11) + (uintptr_t)t13 * 16));
                    gm_l8 = t15;
                    {
                        void * t16 = gm_l7;
                        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)t16));
                        uint64_t t18 = gm_l8;
                        gm_th2bqc58ss467 t19 = gm_l5;
                        gm_t9qkh0rsooc8d t20;
                        GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)0ULL));
                        gm_th2lqbo77pvsc t21 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l6));
                        gm_f_run_exe_4182ncf((void *)&(*(gm_tp3p9lj444cp7 *)gm_out), (void *)NULL, cx, NULL, t17, t20, t18, t19, &t21);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (!t22) {
                goto gm_lb6;
            }
            gm_tcva7d32r7rjb t23 = GM_LD(gm_tcva7d32r7rjb, ((uint8_t *)&gm_l3));
            gm_l9 = t23;
            int64_t t24 = GM_LD(int64_t, ((uint8_t *)&gm_l9));
            uint8_t t25 = (t24 > ((int64_t)0LL));
            if (t25) {
                int64_t t26 = GM_LD(int64_t, ((uint8_t *)&gm_l9));
                gm_tm98ap4112hee t27;
                GM_ST(int64_t, ((uint8_t *)&t27 + 0), t26);
                gm_b16_8 t28;
                GM_ST(void *, (uint8_t *)&t28, (void *)(gm_soka1k58t5da3));
                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(15));
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                gm_th2bqc58ss467 t30 = gm_l5;
                gm_f_collect_rp6p3ji((void *)&(*(gm_tp3p9lj444cp7 *)gm_out), (void *)NULL, cx, NULL, t27, t28, t29, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
            goto gm_lb5;
        }
gm_lb6:;
    }
gm_lb5:;
    {
        gm_b16_8 t31 = gm_l0;
        gm_t9qkh0rsooc8d t32 = gm_l1;
        uint64_t t33 = gm_l4;
        gm_th2bqc58ss467 t34 = gm_l5;
        gm_th2lqbo77pvsc t35 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l6));
        gm_f_run_exe_4182ncf((void *)&(*(gm_tp3p9lj444cp7 *)gm_out), (void *)NULL, cx, NULL, t31, t32, t33, t34, &t35);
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
inline __attribute__((aligned(4))) void gm_f_launch_h699ulv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_t9qkh0rsooc8d a1, void * a2, const void * a3, uint64_t a4, gm_th2bqc58ss467 a5, const void * a6) {
    struct gm_fr_launch_h699ulv F;
    gm_b16_8 gm_l0; /* cmd */
    gm_t9qkh0rsooc8d gm_l1; /* selector */
    void * gm_l2; /* fallback */
    gm_t6did6ki92he6 gm_l3; /* forked */
    uint64_t gm_l4; /* j */
    gm_th2bqc58ss467 gm_l5; /* timeout */
    gm_th2lqbo77pvsc gm_l6; /* cover_dir */
    void * gm_l7; /* fb */
    uint64_t gm_l8; /* k */
    gm_tcva7d32r7rjb gm_l9; /* f */
    GM_STACK_CHECK(&F, 399u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&gm_l3, a3, sizeof gm_l3);
    gm_l4 = a4;
    gm_l5 = a5;
    memcpy(&gm_l6, a6, sizeof gm_l6);
    {
        {
            uint8_t t8 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = GM_LD(void *, ((uint8_t *)&gm_l2));
            gm_l7 = t9;
            {
                {
                    void * t10 = gm_l7;
                    void * t11 = GM_LD(void *, (((uint8_t *)t10) + 16));
                    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 16) + 8));
                    uint64_t t13 = gm_l4;
                    if ((uintptr_t)t13 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t13, t12, gm_srcrq1gl2e1lsg5, 222, 17);
                    uint8_t t14 = (uint8_t)(((((uint8_t *)t11) + (uintptr_t)t13 * 16))[8] != 0);
                    if (!t14) {
                        goto gm_lb4;
                    }
                    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t11) + (uintptr_t)t13 * 16));
                    gm_l8 = t15;
                    {
                        void * t16 = gm_l7;
                        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)t16));
                        uint64_t t18 = gm_l8;
                        gm_th2bqc58ss467 t19 = gm_l5;
                        gm_t9qkh0rsooc8d t20;
                        GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)0ULL));
                        gm_th2lqbo77pvsc t21 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l6));
                        gm_f_run_exe_4182ncf_sso7d0d((void *)&(*(gm_tp3p9lj444cp7 *)gm_out), (void *)NULL, cx, NULL, t17, t20, t18, t19, &t21);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (!t22) {
                goto gm_lb6;
            }
            gm_tcva7d32r7rjb t23 = GM_LD(gm_tcva7d32r7rjb, ((uint8_t *)&gm_l3));
            gm_l9 = t23;
            int64_t t24 = GM_LD(int64_t, ((uint8_t *)&gm_l9));
            uint8_t t25 = (t24 > ((int64_t)0LL));
            if (t25) {
                int64_t t26 = GM_LD(int64_t, ((uint8_t *)&gm_l9));
                gm_tm98ap4112hee t27;
                GM_ST(int64_t, ((uint8_t *)&t27 + 0), t26);
                gm_b16_8 t28;
                GM_ST(void *, (uint8_t *)&t28, (void *)(gm_soka1k58t5da3));
                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(15));
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                gm_th2bqc58ss467 t30 = gm_l5;
                gm_f_collect_rp6p3ji_sso7d0d((void *)&(*(gm_tp3p9lj444cp7 *)gm_out), (void *)NULL, cx, NULL, t27, t28, t29, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
            goto gm_lb5;
        }
gm_lb6:;
    }
gm_lb5:;
    {
        gm_b16_8 t31 = gm_l0;
        gm_t9qkh0rsooc8d t32 = gm_l1;
        uint64_t t33 = gm_l4;
        gm_th2bqc58ss467 t34 = gm_l5;
        gm_th2lqbo77pvsc t35 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l6));
        gm_f_run_exe_4182ncf_sso7d0d((void *)&(*(gm_tp3p9lj444cp7 *)gm_out), (void *)NULL, cx, NULL, t31, t32, t33, t34, &t35);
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
extern __attribute__((aligned(4))) uint8_t gm_f_natively_smocg9v(void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_run_6mplkoc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_run_6mplkoc F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* input */
    uint8_t gm_l3; /* bench */
    gm_b16_8 gm_l4; /* cases */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l10; /* j */
    gm_tf5srh4mp4b3i gm_l11; /* filtered_out */
    uint8_t gm_l13; /* code */
    uint8_t gm_l14; /* code */
    uint8_t gm_l16; /* status */
    uint8_t gm_l17; /* code */
    GM_STACK_CHECK(&F, 1402u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_ti61v4lvflqqm gm_l18;
    uint8_t gm_l19;
    gm_t4ce0jd3tdro4 gm_l20;
    gm_tk5oh6c9vhlab gm_l21;
    gm_tk5oh6c9vhlab gm_l22;
    gm_tk5oh6c9vhlab gm_l23;
    gm_t9qkh0rsooc8d t19 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
    uint8_t t21 = (uint8_t)((t20 == ((uint8_t)12ULL)));
    gm_t9qkh0rsooc8d t22;
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)12ULL));
    gm_l3 = t21;
    {
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 137));
            if (!t23) {
                goto gm_lb2;
            }
            uint8_t t24 = gm_l3;
            if (!t24) {
                goto gm_lb2;
            }
            if (gm_pf454qfrpt6r(cx, gm_s63emi69ethib, 49, gm_srcrq1gl2e1lsg5, 55, 9)) {
                goto gm_lad;
            }
            F.ret = ((uint8_t)2ULL);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 137));
            if (!t25) {
                goto gm_lb4;
            }
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 56));
            if (!t26) {
                goto gm_lb4;
            }
            if (gm_pf454qfrpt6r(cx, gm_sbqjqj9ajcalm, 79, gm_srcrq1gl2e1lsg5, 59, 9)) {
                goto gm_lad;
            }
            F.ret = ((uint8_t)2ULL);
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    uint8_t t27 = gm_l3;
    if (t27) {
        void * t28 = gm_l0;
        gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t28) + 1120));
        gm_l4 = t29;
    } else {
        void * t30 = gm_l0;
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 1080));
        gm_l4 = t31;
    }
    {
        gm_trqfvmjtt4sij t32;
        gm_f_list_5dhgg4i((void *)&t32, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t32;
    }
    gm_b16_8 t33 = gm_l4;
    gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
    gm_l6 = t34;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t35 = gm_l7;
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb5;
            }
            {
                {
                    uint64_t t38 = gm_l7;
                    void * t39 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t41 = gm_l7;
                    gm_trog4c0r80oe0 t42 = GM_LD(gm_trog4c0r80oe0, (((uint8_t *)t39) + (uintptr_t)t41 * 48));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l18 + 0), t38);
                    GM_ST(gm_trog4c0r80oe0, ((uint8_t *)&gm_l18 + 8), t42);
                }
                {
                    {
                        uint64_t t43 = GM_LD(uint64_t, ((uint8_t *)&gm_l18));
                        gm_l8 = t43;
                        {
                            memmove(((uint8_t *)&F.l9), (((uint8_t *)&gm_l18) + 8), 48);
                        }
                        {
                            uint8_t t44 = gm_f_selected_8kh2cc4(&(*(gm_trog4c0r80oe0 *)((uint8_t *)&F.l9)), &(*(gm_th2lqbo77pvsc *)(((uint8_t *)&F.l2) + 80)));
                            if (t44) {
                                void * t45 = (void *)((uint8_t *)&F.l5);
                                uint64_t t46 = gm_l8;
                                gm_b0_1 t47 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t45, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 64, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t48 = gm_l7;
            uint64_t t49 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t49;
        }
    }
gm_lb5:;
    {
        {
            uint8_t t50 = (uint8_t)(((((uint8_t *)&F.l2) + 64))[8] != 0);
            if (!t50) {
                goto gm_lb11;
            }
            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 64));
            gm_l10 = t51;
            uint64_t t52 = gm_l10;
            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
            uint8_t t54 = (t52 >= t53);
            if (t54) {
                uint64_t t55 = gm_l10;
                uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                if (gm_pf454qfrpt6r(cx, gm_sql5f30410gqn, 19, gm_srcrq1gl2e1lsg5, 70, 13)) {
                    goto gm_lad;
                }
                if (gm_pfu8dq5bikbh(cx, &gm_ty6groq37ram, ((uint8_t *)&t55), gm_srcrq1gl2e1lsg5, 70, 13)) {
                    goto gm_lad;
                }
                if (gm_pf454qfrpt6r(cx, gm_sb49lg0fssjs7, 18, gm_srcrq1gl2e1lsg5, 70, 13)) {
                    goto gm_lad;
                }
                if (gm_pfu8dq5bikbh(cx, &gm_ty6groq37ram, ((uint8_t *)&t56), gm_srcrq1gl2e1lsg5, 70, 13)) {
                    goto gm_lad;
                }
                if (gm_pf454qfrpt6r(cx, gm_sq0r7ud0kv45f, 7, gm_srcrq1gl2e1lsg5, 70, 13)) {
                    goto gm_lad;
                }
                F.ret = ((uint8_t)2ULL);
                goto gm_fret;
            }
            {
                void * t57 = gm_l0;
                void * t58 = gm_l0;
                void * t59 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                void * t61 = GM_LD(void *, ((uint8_t *)&F.l5));
                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                uint64_t t63 = gm_l10;
                if ((uintptr_t)t63 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t63, t62, gm_srcrq1gl2e1lsg5, 73, 61);
                uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t61) + (uintptr_t)t63 * 8));
                if ((uintptr_t)t64 >= (uintptr_t)(t60)) gm_trap_index((uintptr_t)t64, t60, gm_srcrq1gl2e1lsg5, 73, 55);
                uint8_t t65 = gm_l3;
                uint32_t t66 = gm_f_entry_of_si4ihfm((void *)NULL, cx, NULL, t58, &(*(gm_trog4c0r80oe0 *)(((uint8_t *)t59) + (uintptr_t)t64 * 48)), t65);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t67 = gm_l1;
                uint8_t t68 = gm_f_run_interp_entry_ssof80s((void *)NULL, cx, NULL, t57, t66, t67, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t68;
                goto gm_fret;
            }
        }
gm_lb11:;
    }
gm_lb10:;
    gm_tf5srh4mp4b3i t69;
    memset(&t69, 0, sizeof t69);
    gm_l11 = t69;
    {
        {
            uint8_t t70 = (uint8_t)(((((uint8_t *)&F.l2) + 80))[16] != 0);
            if (t70) {
                goto gm_lb13;
            }
            gm_l19 = ((uint8_t)0);
            goto gm_lb12;
        }
gm_lb13:;
        {
            gm_l19 = ((uint8_t)1);
            goto gm_lb12;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 76, 8);
    }
gm_lb12:;
    uint8_t t71 = gm_l19;
    if (t71) {
        uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
        uint64_t x76 = t72;
        uint64_t r74 = (uint64_t)(x76 - t73); bool o75 = r74 > x76;
        if (o75) gm_trap("integer overflow in `-`", gm_srcrq1gl2e1lsg5, 76, 49);
        uint64_t t77 = r74;
        gm_tf5srh4mp4b3i t78;
        GM_ST(uint8_t, (uint8_t *)&t78 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t78 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t78 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t78), t77);
        ((uint8_t *)&t78)[8] = 1;
        gm_l11 = t78;
    }
    {
        void * t79 = gm_l0;
        void * t80 = GM_LD(void *, ((uint8_t *)t79));
        void * t81 = GM_LD(void *, ((uint8_t *)t80));
        uint8_t t82 = gm_l3;
        gm_tf5srh4mp4b3i t83 = gm_l11;
        uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 105));
        uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 136));
        gm_node *pn86 = gm_find(cx, 1579066750);
        if (!pn86) gm_trap("no handler installed for effect `Clock`", gm_srcrq1gl2e1lsg5, 77, 133);
        gm_t4ce0jd3tdro4 t87;
        t87 = ((gm_t4ce0jd3tdro4 (*)(void *, gm_node *, gm_node *))pn86->clauses[0])(pn86->env, pn86->hctx, pn86);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l20 = t87;
        uint64_t t88 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
        gm_tdpsdtcbudbml t89;
        GM_ST(uint8_t, (uint8_t *)&t89 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t89 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t89 + 12, 0);
        GM_ST(uint16_t, (uint8_t *)&t89 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t89 + 52, 0);
        GM_ST(void *, ((uint8_t *)&t89 + 0), t81);
        GM_ST(uint8_t, ((uint8_t *)&t89 + 8), t82);
        GM_ST(uint64_t, ((uint8_t *)&t89 + 16), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t89 + 24), ((uint64_t)0ULL));
        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t89 + 32), t83);
        GM_ST(uint8_t, ((uint8_t *)&t89 + 48), t84);
        GM_ST(uint8_t, ((uint8_t *)&t89 + 49), t85);
        GM_ST(uint64_t, ((uint8_t *)&t89 + 56), t88);
        F.l12 = t89;
    }
    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 56));
    if (t90) {
        void * t91 = gm_l0;
        gm_b16_8 t92 = gm_l1;
        gm_b16_8 t93 = gm_l4;
        gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
        gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
        uint8_t t97 = gm_l3;
        void * t98 = (void *)((uint8_t *)&F.l12);
        gm_tk5oh6c9vhlab t99 = gm_f_run_interp_tests_hdiaknr((void *)NULL, cx, NULL, t91, t92, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)), t94, t96, t97, t98);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t99;
        uint8_t t100 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
        if (t100) {
        } else {
            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 1));
            gm_l13 = t101;
            uint8_t t102 = gm_l13;
            F.ret = t102;
            goto gm_fret;
        }
        void * t103 = (void *)((uint8_t *)&F.l12);
        uint8_t t104 = gm_f_finish_2t60fs7((void *)NULL, cx, NULL, t103);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t104;
        goto gm_fret;
    }
    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 137));
    uint8_t t106 = (uint8_t)!t105;
    if (t106) {
        void * t107 = gm_l0;
        gm_b16_8 t108 = gm_l4;
        gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&t108));
        gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
        uint8_t t112 = gm_l3;
        void * t113 = (void *)((uint8_t *)&F.l12);
        gm_tk5oh6c9vhlab t114 = gm_f_run_native_ije4jng((void *)NULL, cx, NULL, t107, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)), t109, t111, t112, t113, ((void *)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t114;
        uint8_t t115 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
        if (t115) {
        } else {
            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 1));
            gm_l14 = t116;
            uint8_t t117 = gm_l14;
            F.ret = t117;
            goto gm_fret;
        }
        void * t118 = (void *)((uint8_t *)&F.l12);
        uint8_t t119 = gm_f_finish_2t60fs7((void *)NULL, cx, NULL, t118);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t119;
        goto gm_fret;
    }
    {
        gm_b16_8 t120 = gm_l1;
        gm_t6j6smj7qoctu t121;
        gm_f_scope_4n0q0tq((void *)&t121, (void *)NULL, cx, NULL, t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t122;
        gm_f_list_1qnmubu((void *)&t122, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tin97tt4ud0s1 t123;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t123 + 0), t122);
        gm_trqfvmjtt4sij t124;
        gm_f_list_go2qg0b((void *)&t124, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t31ebhnaiodh3 t125;
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t125 + 0), t121);
        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&t125 + 32), t123);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t125 + 72), t124);
        F.l15 = t125;
    }
    gm_l16 = ((uint8_t)1ULL);
    {
        void * t126 = gm_l0;
        gm_b16_8 t127 = gm_l4;
        gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
        gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&t129));
        uint8_t t131 = gm_l3;
        void * t132 = (void *)((uint8_t *)&F.l12);
        void * t133 = (void *)((uint8_t *)&F.l15);
        gm_tk5oh6c9vhlab t134 = gm_f_run_native_ije4jng((void *)NULL, cx, NULL, t126, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)), t128, t130, t131, t132, t133);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l23 = t134;
    }
    {
        {
            uint8_t t135 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
            if (!t135) {
                goto gm_lb16;
            }
            void * t136 = (void *)((uint8_t *)&F.l12);
            uint8_t t137 = gm_f_finish_2t60fs7((void *)NULL, cx, NULL, t136);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t137;
            goto gm_lb15;
        }
gm_lb16:;
        {
            uint8_t t138 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
            if (t138) {
                goto gm_lb17;
            }
            uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 1));
            gm_l17 = t139;
            uint8_t t140 = gm_l17;
            gm_l16 = t140;
            goto gm_lb15;
        }
gm_lb17:;
        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 88, 5);
    }
gm_lb15:;
    {
        void * t141 = gm_l0;
        void * t142 = (void *)((uint8_t *)&F.l15);
        void * t143 = (void *)(((uint8_t *)&F.l15) + 32);
        gm_b16_8 t144 = GM_LD(gm_b16_8, (((uint8_t *)&F.l15) + 72));
        gm_b16_8 t145 = GM_LD(gm_b16_8, ((uint8_t *)&t144));
        uint8_t t146 = gm_f_coverage_report_hrhbf22((void *)NULL, cx, NULL, t141, t142, t143, t145, &(*(gm_th2lqbo77pvsc *)(((uint8_t *)&F.l2) + 144)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t147 = (uint8_t)!t146;
        if (t147) {
            F.ret = ((uint8_t)1ULL);
            goto gm_fret;
        }
    }
    uint8_t t148 = gm_l16;
    F.ret = t148;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_run_6mplkoc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_run_6mplkoc F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* input */
    uint8_t gm_l3; /* bench */
    gm_b16_8 gm_l4; /* cases */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l10; /* j */
    gm_tf5srh4mp4b3i gm_l11; /* filtered_out */
    uint8_t gm_l13; /* code */
    uint8_t gm_l14; /* code */
    uint8_t gm_l16; /* status */
    uint8_t gm_l17; /* code */
    GM_STACK_CHECK(&F, 1402u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_ti61v4lvflqqm gm_l18;
    uint8_t gm_l19;
    gm_t4ce0jd3tdro4 gm_l20;
    gm_tk5oh6c9vhlab gm_l21;
    gm_tk5oh6c9vhlab gm_l22;
    gm_tk5oh6c9vhlab gm_l23;
    gm_t9qkh0rsooc8d t19 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l2));
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
    uint8_t t21 = (uint8_t)((t20 == ((uint8_t)12ULL)));
    gm_t9qkh0rsooc8d t22;
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)12ULL));
    gm_l3 = t21;
    {
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 137));
            if (!t23) {
                goto gm_lb2;
            }
            uint8_t t24 = gm_l3;
            if (!t24) {
                goto gm_lb2;
            }
            if (gm_pf454qfrpt6r(cx, gm_s63emi69ethib, 49, gm_srcrq1gl2e1lsg5, 55, 9)) {
                goto gm_lad;
            }
            F.ret = ((uint8_t)2ULL);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 137));
            if (!t25) {
                goto gm_lb4;
            }
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 56));
            if (!t26) {
                goto gm_lb4;
            }
            if (gm_pf454qfrpt6r(cx, gm_sbqjqj9ajcalm, 79, gm_srcrq1gl2e1lsg5, 59, 9)) {
                goto gm_lad;
            }
            F.ret = ((uint8_t)2ULL);
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    uint8_t t27 = gm_l3;
    if (t27) {
        void * t28 = gm_l0;
        gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t28) + 1120));
        gm_l4 = t29;
    } else {
        void * t30 = gm_l0;
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 1080));
        gm_l4 = t31;
    }
    {
        gm_trqfvmjtt4sij t32;
        gm_f_list_5dhgg4i_sso7d0d((void *)&t32, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t32;
    }
    gm_b16_8 t33 = gm_l4;
    gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
    gm_l6 = t34;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t35 = gm_l7;
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb5;
            }
            {
                {
                    uint64_t t38 = gm_l7;
                    void * t39 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t41 = gm_l7;
                    gm_trog4c0r80oe0 t42 = GM_LD(gm_trog4c0r80oe0, (((uint8_t *)t39) + (uintptr_t)t41 * 48));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l18 + 0), t38);
                    GM_ST(gm_trog4c0r80oe0, ((uint8_t *)&gm_l18 + 8), t42);
                }
                {
                    {
                        uint64_t t43 = GM_LD(uint64_t, ((uint8_t *)&gm_l18));
                        gm_l8 = t43;
                        {
                            memmove(((uint8_t *)&F.l9), (((uint8_t *)&gm_l18) + 8), 48);
                        }
                        {
                            uint8_t t44 = gm_f_selected_8kh2cc4(&(*(gm_trog4c0r80oe0 *)((uint8_t *)&F.l9)), &(*(gm_th2lqbo77pvsc *)(((uint8_t *)&F.l2) + 80)));
                            if (t44) {
                                void * t45 = (void *)((uint8_t *)&F.l5);
                                uint64_t t46 = gm_l8;
                                gm_b0_1 t47 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t45, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 64, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t48 = gm_l7;
            uint64_t t49 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t49;
        }
    }
gm_lb5:;
    {
        {
            uint8_t t50 = (uint8_t)(((((uint8_t *)&F.l2) + 64))[8] != 0);
            if (!t50) {
                goto gm_lb11;
            }
            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 64));
            gm_l10 = t51;
            uint64_t t52 = gm_l10;
            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
            uint8_t t54 = (t52 >= t53);
            if (t54) {
                uint64_t t55 = gm_l10;
                uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                if (gm_pf454qfrpt6r(cx, gm_sql5f30410gqn, 19, gm_srcrq1gl2e1lsg5, 70, 13)) {
                    goto gm_lad;
                }
                if (gm_pfu8dq5bikbh(cx, &gm_ty6groq37ram, ((uint8_t *)&t55), gm_srcrq1gl2e1lsg5, 70, 13)) {
                    goto gm_lad;
                }
                if (gm_pf454qfrpt6r(cx, gm_sb49lg0fssjs7, 18, gm_srcrq1gl2e1lsg5, 70, 13)) {
                    goto gm_lad;
                }
                if (gm_pfu8dq5bikbh(cx, &gm_ty6groq37ram, ((uint8_t *)&t56), gm_srcrq1gl2e1lsg5, 70, 13)) {
                    goto gm_lad;
                }
                if (gm_pf454qfrpt6r(cx, gm_sq0r7ud0kv45f, 7, gm_srcrq1gl2e1lsg5, 70, 13)) {
                    goto gm_lad;
                }
                F.ret = ((uint8_t)2ULL);
                goto gm_fret;
            }
            {
                void * t57 = gm_l0;
                void * t58 = gm_l0;
                void * t59 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                void * t61 = GM_LD(void *, ((uint8_t *)&F.l5));
                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                uint64_t t63 = gm_l10;
                if ((uintptr_t)t63 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t63, t62, gm_srcrq1gl2e1lsg5, 73, 61);
                uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t61) + (uintptr_t)t63 * 8));
                if ((uintptr_t)t64 >= (uintptr_t)(t60)) gm_trap_index((uintptr_t)t64, t60, gm_srcrq1gl2e1lsg5, 73, 55);
                uint8_t t65 = gm_l3;
                uint32_t t66 = gm_f_entry_of_si4ihfm_sso7d0d((void *)NULL, cx, NULL, t58, &(*(gm_trog4c0r80oe0 *)(((uint8_t *)t59) + (uintptr_t)t64 * 48)), t65);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t67 = gm_l1;
                uint8_t t68 = gm_f_run_interp_entry_ssof80s_sso7d0d((void *)NULL, cx, NULL, t57, t66, t67, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t68;
                goto gm_fret;
            }
        }
gm_lb11:;
    }
gm_lb10:;
    gm_tf5srh4mp4b3i t69;
    memset(&t69, 0, sizeof t69);
    gm_l11 = t69;
    {
        {
            uint8_t t70 = (uint8_t)(((((uint8_t *)&F.l2) + 80))[16] != 0);
            if (t70) {
                goto gm_lb13;
            }
            gm_l19 = ((uint8_t)0);
            goto gm_lb12;
        }
gm_lb13:;
        {
            gm_l19 = ((uint8_t)1);
            goto gm_lb12;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 76, 8);
    }
gm_lb12:;
    uint8_t t71 = gm_l19;
    if (t71) {
        uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
        uint64_t x76 = t72;
        uint64_t r74 = (uint64_t)(x76 - t73); bool o75 = r74 > x76;
        if (o75) gm_trap("integer overflow in `-`", gm_srcrq1gl2e1lsg5, 76, 49);
        uint64_t t77 = r74;
        gm_tf5srh4mp4b3i t78;
        GM_ST(uint8_t, (uint8_t *)&t78 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t78 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t78 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t78), t77);
        ((uint8_t *)&t78)[8] = 1;
        gm_l11 = t78;
    }
    {
        void * t79 = gm_l0;
        void * t80 = GM_LD(void *, ((uint8_t *)t79));
        void * t81 = GM_LD(void *, ((uint8_t *)t80));
        uint8_t t82 = gm_l3;
        gm_tf5srh4mp4b3i t83 = gm_l11;
        uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 105));
        uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 136));
        gm_node *pn86 = gm_find(cx, 1579066750);
        if (!pn86) gm_trap("no handler installed for effect `Clock`", gm_srcrq1gl2e1lsg5, 77, 133);
        gm_t4ce0jd3tdro4 t87;
        t87 = ((gm_t4ce0jd3tdro4 (*)(void *, gm_node *, gm_node *))pn86->clauses[0])(pn86->env, pn86->hctx, pn86);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l20 = t87;
        uint64_t t88 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
        gm_tdpsdtcbudbml t89;
        GM_ST(uint8_t, (uint8_t *)&t89 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t89 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t89 + 12, 0);
        GM_ST(uint16_t, (uint8_t *)&t89 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t89 + 52, 0);
        GM_ST(void *, ((uint8_t *)&t89 + 0), t81);
        GM_ST(uint8_t, ((uint8_t *)&t89 + 8), t82);
        GM_ST(uint64_t, ((uint8_t *)&t89 + 16), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t89 + 24), ((uint64_t)0ULL));
        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t89 + 32), t83);
        GM_ST(uint8_t, ((uint8_t *)&t89 + 48), t84);
        GM_ST(uint8_t, ((uint8_t *)&t89 + 49), t85);
        GM_ST(uint64_t, ((uint8_t *)&t89 + 56), t88);
        F.l12 = t89;
    }
    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 56));
    if (t90) {
        void * t91 = gm_l0;
        gm_b16_8 t92 = gm_l1;
        gm_b16_8 t93 = gm_l4;
        gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
        gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
        uint8_t t97 = gm_l3;
        void * t98 = (void *)((uint8_t *)&F.l12);
        gm_tk5oh6c9vhlab t99 = gm_f_run_interp_tests_hdiaknr_sso7d0d((void *)NULL, cx, NULL, t91, t92, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)), t94, t96, t97, t98);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t99;
        uint8_t t100 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
        if (t100) {
        } else {
            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 1));
            gm_l13 = t101;
            uint8_t t102 = gm_l13;
            F.ret = t102;
            goto gm_fret;
        }
        void * t103 = (void *)((uint8_t *)&F.l12);
        uint8_t t104 = gm_f_finish_2t60fs7_sso7d0d((void *)NULL, cx, NULL, t103);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t104;
        goto gm_fret;
    }
    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 137));
    uint8_t t106 = (uint8_t)!t105;
    if (t106) {
        void * t107 = gm_l0;
        gm_b16_8 t108 = gm_l4;
        gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&t108));
        gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
        uint8_t t112 = gm_l3;
        void * t113 = (void *)((uint8_t *)&F.l12);
        gm_tk5oh6c9vhlab t114 = gm_f_run_native_ije4jng_sso7d0d((void *)NULL, cx, NULL, t107, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)), t109, t111, t112, t113, ((void *)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t114;
        uint8_t t115 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
        if (t115) {
        } else {
            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 1));
            gm_l14 = t116;
            uint8_t t117 = gm_l14;
            F.ret = t117;
            goto gm_fret;
        }
        void * t118 = (void *)((uint8_t *)&F.l12);
        uint8_t t119 = gm_f_finish_2t60fs7_sso7d0d((void *)NULL, cx, NULL, t118);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t119;
        goto gm_fret;
    }
    {
        gm_b16_8 t120 = gm_l1;
        gm_t6j6smj7qoctu t121;
        gm_f_scope_4n0q0tq_sso7d0d((void *)&t121, (void *)NULL, cx, NULL, t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t122;
        gm_f_list_1qnmubu_sso7d0d((void *)&t122, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tin97tt4ud0s1 t123;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t123 + 0), t122);
        gm_trqfvmjtt4sij t124;
        gm_f_list_go2qg0b_sso7d0d((void *)&t124, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t31ebhnaiodh3 t125;
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t125 + 0), t121);
        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&t125 + 32), t123);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t125 + 72), t124);
        F.l15 = t125;
    }
    gm_l16 = ((uint8_t)1ULL);
    {
        void * t126 = gm_l0;
        gm_b16_8 t127 = gm_l4;
        gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
        gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&t129));
        uint8_t t131 = gm_l3;
        void * t132 = (void *)((uint8_t *)&F.l12);
        void * t133 = (void *)((uint8_t *)&F.l15);
        gm_tk5oh6c9vhlab t134 = gm_f_run_native_ije4jng_sso7d0d((void *)NULL, cx, NULL, t126, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)), t128, t130, t131, t132, t133);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l23 = t134;
    }
    {
        {
            uint8_t t135 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
            if (!t135) {
                goto gm_lb16;
            }
            void * t136 = (void *)((uint8_t *)&F.l12);
            uint8_t t137 = gm_f_finish_2t60fs7_sso7d0d((void *)NULL, cx, NULL, t136);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t137;
            goto gm_lb15;
        }
gm_lb16:;
        {
            uint8_t t138 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
            if (t138) {
                goto gm_lb17;
            }
            uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 1));
            gm_l17 = t139;
            uint8_t t140 = gm_l17;
            gm_l16 = t140;
            goto gm_lb15;
        }
gm_lb17:;
        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 88, 5);
    }
gm_lb15:;
    {
        void * t141 = gm_l0;
        void * t142 = (void *)((uint8_t *)&F.l15);
        void * t143 = (void *)(((uint8_t *)&F.l15) + 32);
        gm_b16_8 t144 = GM_LD(gm_b16_8, (((uint8_t *)&F.l15) + 72));
        gm_b16_8 t145 = GM_LD(gm_b16_8, ((uint8_t *)&t144));
        uint8_t t146 = gm_f_coverage_report_hrhbf22_sso7d0d((void *)NULL, cx, NULL, t141, t142, t143, t145, &(*(gm_th2lqbo77pvsc *)(((uint8_t *)&F.l2) + 144)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t147 = (uint8_t)!t146;
        if (t147) {
            F.ret = ((uint8_t)1ULL);
            goto gm_fret;
        }
    }
    uint8_t t148 = gm_l16;
    F.ret = t148;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_run_all_fj42v4f(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_t9qkh0rsooc8d a1, void * a2, void * a3, gm_b16_8 a4, gm_b16_8 a5, uint64_t a6, gm_th2bqc58ss467 a7, const void * a8, void * a9) {
    struct gm_fr_run_all_fj42v4f F;
    gm_b16_8 gm_l0; /* cmd */
    gm_t9qkh0rsooc8d gm_l1; /* selector */
    void * gm_l2; /* fallback */
    void * gm_l3; /* ip */
    gm_b16_8 gm_l4; /* cases */
    gm_b16_8 gm_l5; /* chosen */
    uint64_t gm_l6; /* jobs */
    gm_th2bqc58ss467 gm_l7; /* timeout */
    gm_th2lqbo77pvsc gm_l8; /* cover_dir */
    void * gm_l9; /* report */
    uint64_t gm_l10; /* n */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_tm98ap4112hee gm_l17; /* t */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* j */
    gm_t6did6ki92he6 gm_l21; /* forked */
    void * gm_l22; /* x */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* j */
    uint64_t gm_l26; /* k */
    void * gm_l27; /* x */
    gm_tcva7d32r7rjb gm_l28; /* f */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    gm_tm98ap4112hee gm_l32; /* t */
    GM_STACK_CHECK(&F, 1689u);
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
    memcpy(&gm_l8, a8, sizeof gm_l8);
    gm_l9 = a9;
    uint8_t gm_l33;
    gm_t62ebbi2i5rkd gm_l34;
    uint8_t gm_l35;
    {
        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        gm_l10 = t44;
        gm_trqfvmjtt4sij t45;
        gm_f_list_7vplt15((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t45;
        gm_b16_8 t46 = gm_l0;
        gm_t9qkh0rsooc8d t47 = gm_l1;
        void * t48 = gm_l2;
        gm_th2bqc58ss467 t49 = gm_l7;
        gm_th2lqbo77pvsc t50 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l8));
        {
            {
                uint8_t t51 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                if (t51) {
                    goto gm_lb2;
                }
                gm_l33 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l33 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 295, 117);
        }
gm_lb1:;
        uint8_t t52 = gm_l33;
        gm_tf5srh4mp4b3i t53;
        memset(&t53, 0, sizeof t53);
        gm_t6did6ki92he6 t54;
        memset(&t54, 0, sizeof t54);
        uint64_t t55 = gm_l10;
        gm_trqfvmjtt4sij t56;
        gm_f_list_86kk1bu((void *)&t56, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t57 = GM_CONV(gm_t88rcucg1b7uk, gm_f_mutex_t7if00c());
        gm_t88rcucg1b7uk t58 = GM_CONV(gm_t88rcucg1b7uk, gm_f_condvar_rp5e3qr());
        gm_tsli1i0j8bcrr t59;
        GM_ST(uint8_t, (uint8_t *)&t59 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t59 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t59 + 20, 0);
        GM_ST(uint16_t, (uint8_t *)&t59 + 74, 0);
        GM_ST(uint32_t, (uint8_t *)&t59 + 76, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 0), t46);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t59 + 16), t47);
        GM_ST(void *, ((uint8_t *)&t59 + 24), t48);
        GM_ST(gm_th2bqc58ss467, ((uint8_t *)&t59 + 32), t49);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t59 + 48), t50);
        GM_ST(uint8_t, ((uint8_t *)&t59 + 72), t52);
        GM_ST(uint8_t, ((uint8_t *)&t59 + 73), ((uint8_t)0));
        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t59 + 80), t53);
        GM_ST(gm_t6did6ki92he6, ((uint8_t *)&t59 + 96), t54);
        GM_ST(uint64_t, ((uint8_t *)&t59 + 120), t55);
        GM_ST(uint64_t, ((uint8_t *)&t59 + 128), ((uint64_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t59 + 136), t56);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 176), t57);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 180), t58);
        F.l12 = t59;
        {
            {
                uint64_t t60 = gm_l6;
                uint8_t t61 = (t60 > ((uint64_t)1ULL));
                if (!t61) {
                    goto gm_lb5;
                }
                uint64_t t62 = gm_l10;
                uint8_t t63 = (t62 > ((uint64_t)1ULL));
                if (!t63) {
                    goto gm_lb5;
                }
                gm_l14 = ((uint64_t)0ULL);
                uint64_t t64 = gm_l10;
                gm_l13 = t64;
                {
                    for (;;) {
                        uint64_t t65 = gm_l14;
                        uint64_t t66 = gm_l13;
                        uint8_t t67 = (t65 < t66);
                        if (!t67) {
                            goto gm_lb6;
                        }
                        {
                            {
                                {
                                    void * t68 = (void *)(((uint8_t *)&F.l12) + 136);
                                    gm_t33ki4t2edp58 t69;
                                    memset(&t69, 0, sizeof t69);
                                    gm_b0_1 t70 = gm_f_push_snfdb36((void *)NULL, cx, NULL, t68, &t69);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb9;
                                }
gm_lb10:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 297, 9);
                            }
gm_lb9:;
                        }
gm_lb8:;
                        uint64_t t71 = gm_l14;
                        uint64_t t72 = (uint64_t)((uint64_t)t71 + (uint64_t)((uint64_t)1ULL));
                        gm_l14 = t72;
                    }
                }
gm_lb6:;
                gm_l16 = ((uint64_t)0ULL);
                uint64_t t73 = gm_l6;
                uint64_t t74 = gm_l10;
                uint8_t t75 = (t73 < t74);
                if (t75) {
                    uint64_t t76 = gm_l6;
                    gm_l15 = t76;
                } else {
                    uint64_t t77 = gm_l10;
                    gm_l15 = t77;
                }
                {
                    for (;;) {
                        uint64_t t78 = gm_l16;
                        uint64_t t79 = gm_l15;
                        uint8_t t80 = (t78 < t79);
                        if (!t80) {
                            goto gm_lb11;
                        }
                        {
                            {
                                {
                                    void * t81 = (void *)((uint8_t *)&F.l12);
                                    gm_t62ebbi2i5rkd t82 = gm_f_spawn_534m93a(((void *)gm_f_worker_s2irjfh), t81);
                                    gm_l34 = t82;
                                    uint8_t t83 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
                                    if (t83) {
                                        gm_tm98ap4112hee t84 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)&gm_l34) + 8));
                                        gm_l17 = t84;
                                    } else {
                                        goto gm_lb11;
                                    }
                                    void * t85 = (void *)((uint8_t *)&F.l11);
                                    gm_tm98ap4112hee t86 = gm_l17;
                                    gm_b0_1 t87 = gm_f_push_6ct7n6b((void *)NULL, cx, NULL, t85, t86);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb14;
                                }
gm_lb15:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 298, 9);
                            }
gm_lb14:;
                        }
gm_lb13:;
                        uint64_t t88 = gm_l16;
                        uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
                        gm_l16 = t89;
                    }
                }
gm_lb11:;
                goto gm_lb4;
            }
gm_lb5:;
        }
gm_lb4:;
    }
    {
        uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
        uint8_t t91 = ((t90 == ((uint64_t)0ULL)));
        if (t91) {
            gm_l19 = ((uint64_t)0ULL);
            uint64_t t92 = gm_l10;
            gm_l18 = t92;
            {
                for (;;) {
                    uint64_t t93 = gm_l19;
                    uint64_t t94 = gm_l18;
                    uint8_t t95 = (t93 < t94);
                    if (!t95) {
                        goto gm_lb16;
                    }
                    {
                        {
                            {
                                uint64_t t96 = gm_l19;
                                gm_l20 = t96;
                                {
                                    memset(&gm_l21, 0, sizeof gm_l21);
                                }
                                {
                                    {
                                        uint8_t t97 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                                        if (!t97) {
                                            goto gm_lb22;
                                        }
                                        void * t98 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                        gm_l22 = t98;
                                        void * t99 = gm_l2;
                                        uint64_t t100 = gm_l20;
                                        uint8_t t101 = gm_f_natively_smocg9v(t99, t100);
                                        uint8_t t102 = (uint8_t)!t101;
                                        if (t102) {
                                            void * t103 = gm_l22;
                                            uint64_t t104 = gm_l20;
                                            gm_tcva7d32r7rjb t105 = gm_f_fork_test_2u613h7((void *)NULL, cx, NULL, t103, t104);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            GM_ST(uint8_t, (uint8_t *)&gm_l21 + 17, 0);
                                            GM_ST(uint16_t, (uint8_t *)&gm_l21 + 18, 0);
                                            GM_ST(uint32_t, (uint8_t *)&gm_l21 + 20, 0);
                                            GM_ST(gm_tcva7d32r7rjb, ((uint8_t *)&gm_l21), t105);
                                            ((uint8_t *)&gm_l21)[16] = 1;
                                        }
                                        goto gm_lb21;
                                    }
gm_lb22:;
                                }
gm_lb21:;
                                {
                                    void * t106 = gm_l9;
                                    void * t107 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    void * t109 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t111 = gm_l20;
                                    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t109) + (uintptr_t)t111 * 8));
                                    if ((uintptr_t)t112 >= (uintptr_t)(t108)) gm_trap_index((uintptr_t)t112, t108, gm_srcrq1gl2e1lsg5, 309, 27);
                                    gm_b16_8 t113 = gm_l0;
                                    gm_t9qkh0rsooc8d t114 = gm_l1;
                                    void * t115 = gm_l2;
                                    uint64_t t116 = gm_l20;
                                    gm_th2bqc58ss467 t117 = gm_l7;
                                    gm_trog4c0r80oe0 t118 = GM_LD(gm_trog4c0r80oe0, (((uint8_t *)t107) + (uintptr_t)t112 * 48));
                                    gm_tp3p9lj444cp7 t119;
                                    gm_f_launch_h699ulv((void *)&t119, (void *)NULL, cx, NULL, t113, t114, t115, &(*(gm_t6did6ki92he6 *)((uint8_t *)&gm_l21)), t116, t117, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l8)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t120 = gm_f_record_abrqivi((void *)NULL, cx, NULL, t106, &t118, &t119);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb19;
                            }
gm_lb20:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 304, 9);
                        }
gm_lb19:;
                    }
gm_lb18:;
                    uint64_t t121 = gm_l19;
                    uint64_t t122 = (uint64_t)((uint64_t)t121 + (uint64_t)((uint64_t)1ULL));
                    gm_l19 = t122;
                }
            }
gm_lb16:;
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        gm_l24 = ((uint64_t)0ULL);
        uint64_t t123 = gm_l10;
        gm_l23 = t123;
    }
    {
        {
            for (;;) {
                uint64_t t124 = gm_l24;
                uint64_t t125 = gm_l23;
                uint8_t t126 = (t124 < t125);
                if (!t126) {
                    goto gm_lb23;
                }
                {
                    {
                        {
                            uint64_t t127 = gm_l24;
                            gm_l25 = t127;
                            void * t128 = (void *)(((uint8_t *)&F.l12) + 176);
                            gm_f_lock_u5lks01(t128);
                            {
                                for (;;) {
                                    void * t129 = GM_LD(void *, (((uint8_t *)&F.l12) + 136));
                                    uint64_t t130 = GM_LD(uint64_t, ((((uint8_t *)&F.l12) + 136) + 8));
                                    uint64_t t131 = gm_l25;
                                    if ((uintptr_t)t131 >= (uintptr_t)(t130)) gm_trap_index((uintptr_t)t131, t130, gm_srcrq1gl2e1lsg5, 315, 15);
                                    {
                                        {
                                            uint8_t t132 = (uint8_t)(((((uint8_t *)t129) + (uintptr_t)t131 * 56))[48] != 0);
                                            if (t132) {
                                                goto gm_lb32;
                                            }
                                            gm_l35 = ((uint8_t)1);
                                            goto gm_lb31;
                                        }
gm_lb32:;
                                        {
                                            gm_l35 = ((uint8_t)0);
                                            goto gm_lb31;
                                        }
gm_lb33:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 315, 15);
                                    }
gm_lb31:;
                                    uint8_t t133 = gm_l35;
                                    if (!t133) {
                                        goto gm_lb28;
                                    }
                                    {
                                        {
                                            {
                                                uint8_t t134 = (uint8_t)(((((uint8_t *)&F.l12) + 80))[8] != 0);
                                                if (!t134) {
                                                    goto gm_lb35;
                                                }
                                                uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 80));
                                                gm_l26 = t135;
                                                {
                                                    {
                                                        uint8_t t136 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                                                        if (!t136) {
                                                            goto gm_lb37;
                                                        }
                                                        void * t137 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                                        gm_l27 = t137;
                                                        gm_tf5srh4mp4b3i t138;
                                                        memset(&t138, 0, sizeof t138);
                                                        GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)&F.l12) + 80), t138);
                                                        void * t139 = (void *)(((uint8_t *)&F.l12) + 176);
                                                        gm_f_unlock_9f1vcl6(t139);
                                                        void * t140 = gm_l27;
                                                        uint64_t t141 = gm_l26;
                                                        gm_tcva7d32r7rjb t142 = gm_f_fork_test_2u613h7((void *)NULL, cx, NULL, t140, t141);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l28 = t142;
                                                        void * t143 = (void *)(((uint8_t *)&F.l12) + 176);
                                                        gm_f_lock_u5lks01(t143);
                                                        gm_tcva7d32r7rjb t144 = gm_l28;
                                                        gm_t6did6ki92he6 t145;
                                                        GM_ST(uint8_t, (uint8_t *)&t145 + 17, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t145 + 18, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t145 + 20, 0);
                                                        GM_ST(gm_tcva7d32r7rjb, ((uint8_t *)&t145), t144);
                                                        ((uint8_t *)&t145)[16] = 1;
                                                        GM_ST(gm_t6did6ki92he6, (((uint8_t *)&F.l12) + 96), t145);
                                                        void * t146 = (void *)(((uint8_t *)&F.l12) + 180);
                                                        gm_f_broadcast_bfak2oh(t146);
                                                        goto gm_lb30;
                                                    }
gm_lb37:;
                                                }
gm_lb36:;
                                                goto gm_lb34;
                                            }
gm_lb35:;
                                        }
gm_lb34:;
                                        void * t147 = (void *)(((uint8_t *)&F.l12) + 180);
                                        void * t148 = (void *)(((uint8_t *)&F.l12) + 176);
                                        gm_f_wait_k1r8nlm(t147, t148);
                                    }
gm_lb30:;
                                }
                            }
gm_lb28:;
                            void * t149 = GM_LD(void *, (((uint8_t *)&F.l12) + 136));
                            uint64_t t150 = GM_LD(uint64_t, ((((uint8_t *)&F.l12) + 136) + 8));
                            uint64_t t151 = gm_l25;
                            if ((uintptr_t)t151 >= (uintptr_t)(t150)) gm_trap_index((uintptr_t)t151, t150, gm_srcrq1gl2e1lsg5, 330, 14);
                            uint8_t t152 = (uint8_t)(((((uint8_t *)t149) + (uintptr_t)t151 * 56))[48] != 0);
                            if (t152) {
                                memmove(((uint8_t *)&F.l29), (((uint8_t *)t149) + (uintptr_t)t151 * 56), 48);
                            } else {
                                gm_trap("reached `@unreachable()`", gm_srcrq1gl2e1lsg5, 330, 33);
                            }
                            void * t153 = (void *)(((uint8_t *)&F.l12) + 176);
                            gm_f_unlock_9f1vcl6(t153);
                            {
                                void * t154 = gm_l9;
                                void * t155 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t156 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                void * t157 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint64_t t159 = gm_l25;
                                uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)t157) + (uintptr_t)t159 * 8));
                                if ((uintptr_t)t160 >= (uintptr_t)(t156)) gm_trap_index((uintptr_t)t160, t156, gm_srcrq1gl2e1lsg5, 332, 23);
                                gm_b0_1 t161 = gm_f_record_abrqivi((void *)NULL, cx, NULL, t154, &(*(gm_trog4c0r80oe0 *)(((uint8_t *)t155) + (uintptr_t)t160 * 48)), &(*(gm_tp3p9lj444cp7 *)((uint8_t *)&F.l29)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb26;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 313, 5);
                    }
gm_lb26:;
                }
gm_lb25:;
                uint64_t t162 = gm_l24;
                uint64_t t163 = (uint64_t)((uint64_t)t162 + (uint64_t)((uint64_t)1ULL));
                gm_l24 = t163;
            }
        }
gm_lb23:;
    }
    {
        gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_l30 = t164;
        gm_l31 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t165 = gm_l31;
                uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                uint8_t t167 = (t165 < t166);
                if (!t167) {
                    goto gm_lb38;
                }
                {
                    void * t168 = GM_LD(void *, ((uint8_t *)&gm_l30));
                    uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                    uint64_t t170 = gm_l31;
                    {
                        {
                            gm_tm98ap4112hee t171 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)t168) + (uintptr_t)t170 * 8));
                            gm_l32 = t171;
                            gm_tm98ap4112hee t172 = gm_l32;
                            gm_f_join_r8j2dp1(GM_CONV(gm_csfq64m1m1rt6m, t172));
                            goto gm_lb41;
                        }
gm_lb42:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 334, 5);
                    }
gm_lb41:;
                }
gm_lb40:;
                uint64_t t173 = gm_l31;
                uint64_t t174 = (uint64_t)((uint64_t)t173 + (uint64_t)((uint64_t)1ULL));
                gm_l31 = t174;
            }
        }
gm_lb38:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_run_all_fj42v4f_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_t9qkh0rsooc8d a1, void * a2, void * a3, gm_b16_8 a4, gm_b16_8 a5, uint64_t a6, gm_th2bqc58ss467 a7, const void * a8, void * a9) {
    struct gm_fr_run_all_fj42v4f F;
    gm_b16_8 gm_l0; /* cmd */
    gm_t9qkh0rsooc8d gm_l1; /* selector */
    void * gm_l2; /* fallback */
    void * gm_l3; /* ip */
    gm_b16_8 gm_l4; /* cases */
    gm_b16_8 gm_l5; /* chosen */
    uint64_t gm_l6; /* jobs */
    gm_th2bqc58ss467 gm_l7; /* timeout */
    gm_th2lqbo77pvsc gm_l8; /* cover_dir */
    void * gm_l9; /* report */
    uint64_t gm_l10; /* n */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_tm98ap4112hee gm_l17; /* t */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* j */
    gm_t6did6ki92he6 gm_l21; /* forked */
    void * gm_l22; /* x */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* j */
    uint64_t gm_l26; /* k */
    void * gm_l27; /* x */
    gm_tcva7d32r7rjb gm_l28; /* f */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    gm_tm98ap4112hee gm_l32; /* t */
    GM_STACK_CHECK(&F, 1689u);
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
    memcpy(&gm_l8, a8, sizeof gm_l8);
    gm_l9 = a9;
    uint8_t gm_l33;
    gm_t62ebbi2i5rkd gm_l34;
    uint8_t gm_l35;
    {
        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        gm_l10 = t44;
        gm_trqfvmjtt4sij t45;
        gm_f_list_7vplt15_sso7d0d((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t45;
        gm_b16_8 t46 = gm_l0;
        gm_t9qkh0rsooc8d t47 = gm_l1;
        void * t48 = gm_l2;
        gm_th2bqc58ss467 t49 = gm_l7;
        gm_th2lqbo77pvsc t50 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l8));
        {
            {
                uint8_t t51 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                if (t51) {
                    goto gm_lb2;
                }
                gm_l33 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l33 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 295, 117);
        }
gm_lb1:;
        uint8_t t52 = gm_l33;
        gm_tf5srh4mp4b3i t53;
        memset(&t53, 0, sizeof t53);
        gm_t6did6ki92he6 t54;
        memset(&t54, 0, sizeof t54);
        uint64_t t55 = gm_l10;
        gm_trqfvmjtt4sij t56;
        gm_f_list_86kk1bu_sso7d0d((void *)&t56, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t57 = GM_CONV(gm_t88rcucg1b7uk, gm_f_mutex_t7if00c());
        gm_t88rcucg1b7uk t58 = GM_CONV(gm_t88rcucg1b7uk, gm_f_condvar_rp5e3qr());
        gm_tsli1i0j8bcrr t59;
        GM_ST(uint8_t, (uint8_t *)&t59 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t59 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t59 + 20, 0);
        GM_ST(uint16_t, (uint8_t *)&t59 + 74, 0);
        GM_ST(uint32_t, (uint8_t *)&t59 + 76, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 0), t46);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t59 + 16), t47);
        GM_ST(void *, ((uint8_t *)&t59 + 24), t48);
        GM_ST(gm_th2bqc58ss467, ((uint8_t *)&t59 + 32), t49);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t59 + 48), t50);
        GM_ST(uint8_t, ((uint8_t *)&t59 + 72), t52);
        GM_ST(uint8_t, ((uint8_t *)&t59 + 73), ((uint8_t)0));
        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t59 + 80), t53);
        GM_ST(gm_t6did6ki92he6, ((uint8_t *)&t59 + 96), t54);
        GM_ST(uint64_t, ((uint8_t *)&t59 + 120), t55);
        GM_ST(uint64_t, ((uint8_t *)&t59 + 128), ((uint64_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t59 + 136), t56);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 176), t57);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 180), t58);
        F.l12 = t59;
        {
            {
                uint64_t t60 = gm_l6;
                uint8_t t61 = (t60 > ((uint64_t)1ULL));
                if (!t61) {
                    goto gm_lb5;
                }
                uint64_t t62 = gm_l10;
                uint8_t t63 = (t62 > ((uint64_t)1ULL));
                if (!t63) {
                    goto gm_lb5;
                }
                gm_l14 = ((uint64_t)0ULL);
                uint64_t t64 = gm_l10;
                gm_l13 = t64;
                {
                    for (;;) {
                        uint64_t t65 = gm_l14;
                        uint64_t t66 = gm_l13;
                        uint8_t t67 = (t65 < t66);
                        if (!t67) {
                            goto gm_lb6;
                        }
                        {
                            {
                                {
                                    void * t68 = (void *)(((uint8_t *)&F.l12) + 136);
                                    gm_t33ki4t2edp58 t69;
                                    memset(&t69, 0, sizeof t69);
                                    gm_b0_1 t70 = gm_f_push_snfdb36_sso7d0d((void *)NULL, cx, NULL, t68, &t69);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb9;
                                }
gm_lb10:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 297, 9);
                            }
gm_lb9:;
                        }
gm_lb8:;
                        uint64_t t71 = gm_l14;
                        uint64_t t72 = (uint64_t)((uint64_t)t71 + (uint64_t)((uint64_t)1ULL));
                        gm_l14 = t72;
                    }
                }
gm_lb6:;
                gm_l16 = ((uint64_t)0ULL);
                uint64_t t73 = gm_l6;
                uint64_t t74 = gm_l10;
                uint8_t t75 = (t73 < t74);
                if (t75) {
                    uint64_t t76 = gm_l6;
                    gm_l15 = t76;
                } else {
                    uint64_t t77 = gm_l10;
                    gm_l15 = t77;
                }
                {
                    for (;;) {
                        uint64_t t78 = gm_l16;
                        uint64_t t79 = gm_l15;
                        uint8_t t80 = (t78 < t79);
                        if (!t80) {
                            goto gm_lb11;
                        }
                        {
                            {
                                {
                                    void * t81 = (void *)((uint8_t *)&F.l12);
                                    gm_t62ebbi2i5rkd t82 = gm_f_spawn_534m93a(((void *)gm_f_worker_s2irjfh), t81);
                                    gm_l34 = t82;
                                    uint8_t t83 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
                                    if (t83) {
                                        gm_tm98ap4112hee t84 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)&gm_l34) + 8));
                                        gm_l17 = t84;
                                    } else {
                                        goto gm_lb11;
                                    }
                                    void * t85 = (void *)((uint8_t *)&F.l11);
                                    gm_tm98ap4112hee t86 = gm_l17;
                                    gm_b0_1 t87 = gm_f_push_6ct7n6b_sso7d0d((void *)NULL, cx, NULL, t85, t86);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb14;
                                }
gm_lb15:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 298, 9);
                            }
gm_lb14:;
                        }
gm_lb13:;
                        uint64_t t88 = gm_l16;
                        uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
                        gm_l16 = t89;
                    }
                }
gm_lb11:;
                goto gm_lb4;
            }
gm_lb5:;
        }
gm_lb4:;
    }
    {
        uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
        uint8_t t91 = ((t90 == ((uint64_t)0ULL)));
        if (t91) {
            gm_l19 = ((uint64_t)0ULL);
            uint64_t t92 = gm_l10;
            gm_l18 = t92;
            {
                for (;;) {
                    uint64_t t93 = gm_l19;
                    uint64_t t94 = gm_l18;
                    uint8_t t95 = (t93 < t94);
                    if (!t95) {
                        goto gm_lb16;
                    }
                    {
                        {
                            {
                                uint64_t t96 = gm_l19;
                                gm_l20 = t96;
                                {
                                    memset(&gm_l21, 0, sizeof gm_l21);
                                }
                                {
                                    {
                                        uint8_t t97 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                                        if (!t97) {
                                            goto gm_lb22;
                                        }
                                        void * t98 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                        gm_l22 = t98;
                                        void * t99 = gm_l2;
                                        uint64_t t100 = gm_l20;
                                        uint8_t t101 = gm_f_natively_smocg9v(t99, t100);
                                        uint8_t t102 = (uint8_t)!t101;
                                        if (t102) {
                                            void * t103 = gm_l22;
                                            uint64_t t104 = gm_l20;
                                            gm_tcva7d32r7rjb t105 = gm_f_fork_test_2u613h7_sso7d0d((void *)NULL, cx, NULL, t103, t104);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            GM_ST(uint8_t, (uint8_t *)&gm_l21 + 17, 0);
                                            GM_ST(uint16_t, (uint8_t *)&gm_l21 + 18, 0);
                                            GM_ST(uint32_t, (uint8_t *)&gm_l21 + 20, 0);
                                            GM_ST(gm_tcva7d32r7rjb, ((uint8_t *)&gm_l21), t105);
                                            ((uint8_t *)&gm_l21)[16] = 1;
                                        }
                                        goto gm_lb21;
                                    }
gm_lb22:;
                                }
gm_lb21:;
                                {
                                    void * t106 = gm_l9;
                                    void * t107 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    void * t109 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t111 = gm_l20;
                                    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t109) + (uintptr_t)t111 * 8));
                                    if ((uintptr_t)t112 >= (uintptr_t)(t108)) gm_trap_index((uintptr_t)t112, t108, gm_srcrq1gl2e1lsg5, 309, 27);
                                    gm_b16_8 t113 = gm_l0;
                                    gm_t9qkh0rsooc8d t114 = gm_l1;
                                    void * t115 = gm_l2;
                                    uint64_t t116 = gm_l20;
                                    gm_th2bqc58ss467 t117 = gm_l7;
                                    gm_trog4c0r80oe0 t118 = GM_LD(gm_trog4c0r80oe0, (((uint8_t *)t107) + (uintptr_t)t112 * 48));
                                    gm_tp3p9lj444cp7 t119;
                                    gm_f_launch_h699ulv_sso7d0d((void *)&t119, (void *)NULL, cx, NULL, t113, t114, t115, &(*(gm_t6did6ki92he6 *)((uint8_t *)&gm_l21)), t116, t117, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l8)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t120 = gm_f_record_abrqivi_sso7d0d((void *)NULL, cx, NULL, t106, &t118, &t119);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb19;
                            }
gm_lb20:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 304, 9);
                        }
gm_lb19:;
                    }
gm_lb18:;
                    uint64_t t121 = gm_l19;
                    uint64_t t122 = (uint64_t)((uint64_t)t121 + (uint64_t)((uint64_t)1ULL));
                    gm_l19 = t122;
                }
            }
gm_lb16:;
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        gm_l24 = ((uint64_t)0ULL);
        uint64_t t123 = gm_l10;
        gm_l23 = t123;
    }
    {
        {
            for (;;) {
                uint64_t t124 = gm_l24;
                uint64_t t125 = gm_l23;
                uint8_t t126 = (t124 < t125);
                if (!t126) {
                    goto gm_lb23;
                }
                {
                    {
                        {
                            uint64_t t127 = gm_l24;
                            gm_l25 = t127;
                            void * t128 = (void *)(((uint8_t *)&F.l12) + 176);
                            gm_f_lock_u5lks01(t128);
                            {
                                for (;;) {
                                    void * t129 = GM_LD(void *, (((uint8_t *)&F.l12) + 136));
                                    uint64_t t130 = GM_LD(uint64_t, ((((uint8_t *)&F.l12) + 136) + 8));
                                    uint64_t t131 = gm_l25;
                                    if ((uintptr_t)t131 >= (uintptr_t)(t130)) gm_trap_index((uintptr_t)t131, t130, gm_srcrq1gl2e1lsg5, 315, 15);
                                    {
                                        {
                                            uint8_t t132 = (uint8_t)(((((uint8_t *)t129) + (uintptr_t)t131 * 56))[48] != 0);
                                            if (t132) {
                                                goto gm_lb32;
                                            }
                                            gm_l35 = ((uint8_t)1);
                                            goto gm_lb31;
                                        }
gm_lb32:;
                                        {
                                            gm_l35 = ((uint8_t)0);
                                            goto gm_lb31;
                                        }
gm_lb33:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 315, 15);
                                    }
gm_lb31:;
                                    uint8_t t133 = gm_l35;
                                    if (!t133) {
                                        goto gm_lb28;
                                    }
                                    {
                                        {
                                            {
                                                uint8_t t134 = (uint8_t)(((((uint8_t *)&F.l12) + 80))[8] != 0);
                                                if (!t134) {
                                                    goto gm_lb35;
                                                }
                                                uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 80));
                                                gm_l26 = t135;
                                                {
                                                    {
                                                        uint8_t t136 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                                                        if (!t136) {
                                                            goto gm_lb37;
                                                        }
                                                        void * t137 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                                        gm_l27 = t137;
                                                        gm_tf5srh4mp4b3i t138;
                                                        memset(&t138, 0, sizeof t138);
                                                        GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)&F.l12) + 80), t138);
                                                        void * t139 = (void *)(((uint8_t *)&F.l12) + 176);
                                                        gm_f_unlock_9f1vcl6(t139);
                                                        void * t140 = gm_l27;
                                                        uint64_t t141 = gm_l26;
                                                        gm_tcva7d32r7rjb t142 = gm_f_fork_test_2u613h7_sso7d0d((void *)NULL, cx, NULL, t140, t141);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l28 = t142;
                                                        void * t143 = (void *)(((uint8_t *)&F.l12) + 176);
                                                        gm_f_lock_u5lks01(t143);
                                                        gm_tcva7d32r7rjb t144 = gm_l28;
                                                        gm_t6did6ki92he6 t145;
                                                        GM_ST(uint8_t, (uint8_t *)&t145 + 17, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t145 + 18, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t145 + 20, 0);
                                                        GM_ST(gm_tcva7d32r7rjb, ((uint8_t *)&t145), t144);
                                                        ((uint8_t *)&t145)[16] = 1;
                                                        GM_ST(gm_t6did6ki92he6, (((uint8_t *)&F.l12) + 96), t145);
                                                        void * t146 = (void *)(((uint8_t *)&F.l12) + 180);
                                                        gm_f_broadcast_bfak2oh(t146);
                                                        goto gm_lb30;
                                                    }
gm_lb37:;
                                                }
gm_lb36:;
                                                goto gm_lb34;
                                            }
gm_lb35:;
                                        }
gm_lb34:;
                                        void * t147 = (void *)(((uint8_t *)&F.l12) + 180);
                                        void * t148 = (void *)(((uint8_t *)&F.l12) + 176);
                                        gm_f_wait_k1r8nlm(t147, t148);
                                    }
gm_lb30:;
                                }
                            }
gm_lb28:;
                            void * t149 = GM_LD(void *, (((uint8_t *)&F.l12) + 136));
                            uint64_t t150 = GM_LD(uint64_t, ((((uint8_t *)&F.l12) + 136) + 8));
                            uint64_t t151 = gm_l25;
                            if ((uintptr_t)t151 >= (uintptr_t)(t150)) gm_trap_index((uintptr_t)t151, t150, gm_srcrq1gl2e1lsg5, 330, 14);
                            uint8_t t152 = (uint8_t)(((((uint8_t *)t149) + (uintptr_t)t151 * 56))[48] != 0);
                            if (t152) {
                                memmove(((uint8_t *)&F.l29), (((uint8_t *)t149) + (uintptr_t)t151 * 56), 48);
                            } else {
                                gm_trap("reached `@unreachable()`", gm_srcrq1gl2e1lsg5, 330, 33);
                            }
                            void * t153 = (void *)(((uint8_t *)&F.l12) + 176);
                            gm_f_unlock_9f1vcl6(t153);
                            {
                                void * t154 = gm_l9;
                                void * t155 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t156 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                void * t157 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint64_t t159 = gm_l25;
                                uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)t157) + (uintptr_t)t159 * 8));
                                if ((uintptr_t)t160 >= (uintptr_t)(t156)) gm_trap_index((uintptr_t)t160, t156, gm_srcrq1gl2e1lsg5, 332, 23);
                                gm_b0_1 t161 = gm_f_record_abrqivi_sso7d0d((void *)NULL, cx, NULL, t154, &(*(gm_trog4c0r80oe0 *)(((uint8_t *)t155) + (uintptr_t)t160 * 48)), &(*(gm_tp3p9lj444cp7 *)((uint8_t *)&F.l29)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb26;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 313, 5);
                    }
gm_lb26:;
                }
gm_lb25:;
                uint64_t t162 = gm_l24;
                uint64_t t163 = (uint64_t)((uint64_t)t162 + (uint64_t)((uint64_t)1ULL));
                gm_l24 = t163;
            }
        }
gm_lb23:;
    }
    {
        gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_l30 = t164;
        gm_l31 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t165 = gm_l31;
                uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                uint8_t t167 = (t165 < t166);
                if (!t167) {
                    goto gm_lb38;
                }
                {
                    void * t168 = GM_LD(void *, ((uint8_t *)&gm_l30));
                    uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                    uint64_t t170 = gm_l31;
                    {
                        {
                            gm_tm98ap4112hee t171 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)t168) + (uintptr_t)t170 * 8));
                            gm_l32 = t171;
                            gm_tm98ap4112hee t172 = gm_l32;
                            gm_f_join_r8j2dp1(GM_CONV(gm_csfq64m1m1rt6m, t172));
                            goto gm_lb41;
                        }
gm_lb42:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 334, 5);
                    }
gm_lb41:;
                }
gm_lb40:;
                uint64_t t173 = gm_l31;
                uint64_t t174 = (uint64_t)((uint64_t)t173 + (uint64_t)((uint64_t)1ULL));
                gm_l31 = t174;
            }
        }
gm_lb38:;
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
__attribute__((aligned(4))) gm_tk5oh6c9vhlab gm_f_run_interp_tests_hdiaknr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_b16_8 a3, gm_b16_8 a4, uint8_t a5, void * a6) {
    struct gm_fr_run_interp_tests_hdiaknr F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* input */
    gm_b16_8 gm_l3; /* cases */
    gm_b16_8 gm_l4; /* chosen */
    uint8_t gm_l5; /* bench */
    void * gm_l6; /* report */
    gm_b16_8 gm_l7; /* args */
    uint64_t gm_l9; /* jobs */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* e */
    gm_b16_8 gm_l22; /* dir */
    gm_b16_8 gm_l23; /* native_cmd */
    gm_t6j6smj7qoctu gm_l24; /* fallback */
    GM_STACK_CHECK(&F, 3673u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_b16_8 gm_l25;
    gm_t5uv522f0p612 gm_l26;
    gm_t5b1mch1fecuc gm_l27;
    {
        gm_node *pn15 = gm_find(cx, 621690230);
        if (!pn15) gm_trap("no handler installed for effect `Env`", gm_srcrq1gl2e1lsg5, 171, 13);
        gm_b16_8 t16;
        if (pn15->kind == GM_NATIVE) {
            size_t argn; const void *argp = gm_args(&argn);
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(argp));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(argn));
            t16 = t17;
        } else {
            t16 = ((gm_b16_8 (*)(void *, gm_node *, gm_node *))pn15->clauses[0])(pn15->env, pn15->hctx, pn15);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t16;
        {
            gm_trqfvmjtt4sij t18;
            gm_f_list_epvducg((void *)&t18, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l8 = t18;
        }
        void * t19 = (void *)((uint8_t *)&F.l8);
        gm_b16_8 t20 = gm_f_executable_lr5dqch((void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t21 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t22 = (void *)((uint8_t *)&F.l8);
        void * t23 = GM_LD(void *, ((uint8_t *)&gm_l7));
        uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t24, gm_srcrq1gl2e1lsg5, 174, 14);
        gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t23) + (uintptr_t)((uint64_t)1ULL) * 16));
        gm_b0_1 t26 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t22, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t27 = (void *)((uint8_t *)&F.l8);
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_sdv4asmg9feh5));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(11));
        gm_b0_1 t29 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t30 = (void *)((uint8_t *)&F.l8);
        void * t31 = GM_LD(void *, ((uint8_t *)&gm_l7));
        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
        uint64_t t33 = (uintptr_t)((uint64_t)2ULL);
        uint64_t t34 = (uintptr_t)t32;
        if (t33 > t34 || t34 > (uintptr_t)t32) gm_trap_slice(t33, t34, t32, gm_srcrq1gl2e1lsg5, 176, 16);
        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)((uint64_t)2ULL);
        gm_b16_8 t36;
        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t31 + (uintptr_t)((uint64_t)2ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
        gm_b0_1 t37 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t30, t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t38 = gm_l5;
        if (t38) {
            gm_l9 = ((uint64_t)1ULL);
        } else {
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)a2) + 112));
            gm_l9 = t39;
        }
        {
            gm_trqfvmjtt4sij t40;
            gm_f_list_go2qg0b((void *)&t40, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l10 = t40;
        }
        gm_b16_8 t41 = gm_l4;
        gm_l11 = t41;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t42 = gm_l12;
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t44 = (t42 < t43);
                if (!t44) {
                    goto gm_lb2;
                }
                {
                    void * t45 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t47 = gm_l12;
                    {
                        {
                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t45) + (uintptr_t)t47 * 8));
                            gm_l13 = t48;
                            void * t49 = (void *)((uint8_t *)&F.l10);
                            void * t50 = gm_l0;
                            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t53 = gm_l13;
                            if ((uintptr_t)t53 >= (uintptr_t)(t52)) gm_trap_index((uintptr_t)t53, t52, gm_srcrq1gl2e1lsg5, 179, 46);
                            uint8_t t54 = gm_l5;
                            uint32_t t55 = gm_f_entry_of_si4ihfm((void *)NULL, cx, NULL, t50, &(*(gm_trog4c0r80oe0 *)(((uint8_t *)t51) + (uintptr_t)t53 * 48)), t54);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t56 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t49, t55);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 179, 5);
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t57 = gm_l12;
                uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t58;
            }
        }
gm_lb2:;
        void * t59 = gm_l0;
        gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
        uint8_t t62 = gm_f_prepare_codegen_4hnlio1((void *)NULL, cx, NULL, t59, t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t63 = (uint8_t)!t62;
        if (t63) {
            gm_tk5oh6c9vhlab t64;
            ((uint8_t *)&t64)[0] = 1;
            GM_ST(uint8_t, ((uint8_t *)&t64 + 1), ((uint8_t)1ULL));
            F.ret = t64;
            goto gm_fret;
        }
        {
            void * t65 = gm_l0;
            gm_b16_8 t66 = gm_l1;
            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
            gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
            gm_t4f862nh4dv5t t69 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)a2));
            gm_tmmvkmmmc5na7 t70;
            GM_ST(void *, ((uint8_t *)&t70 + 0), t65);
            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 8), t66);
            GM_ST(gm_t4f862nh4dv5t, ((uint8_t *)&t70 + 24), t69);
            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 616), t68);
            F.l14 = t70;
        }
        {
            gm_trqfvmjtt4sij t71;
            gm_f_list_go2qg0b((void *)&t71, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l15 = t71;
        }
        {
            gm_trqfvmjtt4sij t72;
            gm_f_list_fsi5en1((void *)&t72, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l16 = t72;
        }
        {
            void * t73 = gm_l0;
            gm_taes8ijeapj5t t74;
            gm_f_prog_dsf83jn((void *)&t74, (void *)NULL, cx, NULL, t73);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l17 = t74;
        }
        gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
        gm_l18 = t75;
        gm_l19 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t76 = gm_l19;
                uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint8_t t78 = (t76 < t77);
                if (!t78) {
                    goto gm_lb7;
                }
                {
                    void * t79 = GM_LD(void *, ((uint8_t *)&gm_l18));
                    uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint64_t t81 = gm_l19;
                    {
                        {
                            uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)t79) + (uintptr_t)t81 * 4));
                            gm_l20 = t82;
                            void * t83 = (void *)((uint8_t *)&F.l17);
                            uint32_t t84 = gm_l20;
                            uint8_t t85 = gm_f_needs_native_kvptfrn((void *)NULL, cx, NULL, t83, t84);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (t85) {
                                void * t86 = (void *)((uint8_t *)&F.l16);
                                uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                gm_tf5srh4mp4b3i t88;
                                GM_ST(uint8_t, (uint8_t *)&t88 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t88 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t88 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t88), t87);
                                ((uint8_t *)&t88)[8] = 1;
                                gm_b0_1 t89 = gm_f_push_s4q134v((void *)NULL, cx, NULL, t86, t88);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t90 = (void *)((uint8_t *)&F.l15);
                                uint32_t t91 = gm_l20;
                                gm_b0_1 t92 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t90, t91);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t93 = (void *)((uint8_t *)&F.l16);
                                gm_tf5srh4mp4b3i t94;
                                memset(&t94, 0, sizeof t94);
                                gm_b0_1 t95 = gm_f_push_s4q134v((void *)NULL, cx, NULL, t93, t94);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb10;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 186, 5);
                    }
gm_lb10:;
                }
gm_lb9:;
                uint64_t t96 = gm_l19;
                uint64_t t97 = (uint64_t)((uint64_t)t96 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t97;
            }
        }
gm_lb7:;
        uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
        uint8_t t99 = ((t98 == ((uint64_t)0ULL)));
        if (t99) {
            gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
            gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&t100));
            void * t102 = (void *)((uint8_t *)&F.l14);
            gm_b16_8 t103 = gm_l3;
            gm_b16_8 t104 = gm_l4;
            uint64_t t105 = gm_l9;
            gm_th2bqc58ss467 t106 = GM_LD(gm_th2bqc58ss467, (((uint8_t *)a2) + 120));
            gm_th2lqbo77pvsc t107;
            memset(&t107, 0, sizeof t107);
            void * t108 = gm_l6;
            gm_t9qkh0rsooc8d t109;
            GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)1ULL));
            gm_b0_1 t110 = gm_f_run_all_fj42v4f((void *)NULL, cx, NULL, t101, t109, ((void *)0), t102, t103, t104, t105, t106, &t107, t108);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tk5oh6c9vhlab t111;
            GM_ST(uint8_t, (uint8_t *)&t111 + 1, 0);
            ((uint8_t *)&t111)[0] = 0;
            GM_ST(gm_b0_1, ((uint8_t *)&t111 + 1), GM_ZERO(gm_b0_1));
            F.ret = t111;
            goto gm_fret;
        }
        GM_UNSPECIFIED(((uint8_t *)&F.l21), 4096);
        {
            gm_b16_8 t112 = gm_f_temp_dir_i6apmsd((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t113 = gm_l5;
            if (t113) {
                gm_b16_8 t114;
                GM_ST(void *, (uint8_t *)&t114, (void *)(gm_shg1pn1r3sjgi));
                GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(12));
                gm_l25 = t114;
            } else {
                gm_b16_8 t115;
                GM_ST(void *, (uint8_t *)&t115, (void *)(gm_s79el5a3kii78));
                GM_ST(uintptr_t, (uint8_t *)&t115 + 8, (uintptr_t)(11));
                gm_l25 = t115;
            }
            gm_b16_8 t116 = gm_l25;
            void * t117 = (void *)((uint8_t *)&F.l21);
            uint64_t t118 = ((uintptr_t)((uint64_t)4096ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t119;
            GM_ST(void *, (uint8_t *)&t119, (void *)(((uint8_t *)t117 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t119 + 8, (uintptr_t)(t118));
            gm_f_make_temp_dir_vi8f88d((void *)&gm_l26, (void *)NULL, cx, NULL, t112, t116, t119);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t120 = (uint8_t)!((((uint8_t *)&gm_l26))[0] != 0);
        if (t120) {
            gm_b16_8 t121 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l26) + 8));
            gm_l22 = t121;
        } else {
            gm_b16_8 t122 = gm_f_temp_dir_i6apmsd((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_svaibtfuu0gf2, 47, gm_srcrq1gl2e1lsg5, 200, 9)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t122) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t122)), GM_LD(uintptr_t, ((uint8_t *)&t122) + 8), gm_srcrq1gl2e1lsg5, 200, 9))) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_s06m3met1mb9v, 2, gm_srcrq1gl2e1lsg5, 200, 9)) {
                goto gm_lad;
            }
            gm_tk5oh6c9vhlab t123;
            ((uint8_t *)&t123)[0] = 1;
            GM_ST(uint8_t, ((uint8_t *)&t123 + 1), ((uint8_t)1ULL));
            F.ret = t123;
            goto gm_fret;
        }
        {
            void * t124 = gm_l0;
            gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
            gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
            gm_b16_8 t127 = gm_l22;
            gm_t4f862nh4dv5t t128 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)a2));
            gm_f_build_tests_mmafq15((void *)&gm_l27, (void *)NULL, cx, NULL, t124, &t128, t126, t127);
            if (gm_unw.kind) {
                goto gm_ld14_1;
            }
        }
        uint8_t t129 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
        if (t129) {
        } else {
            uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 8));
            gm_tk5oh6c9vhlab t131;
            ((uint8_t *)&t131)[0] = 1;
            GM_ST(uint8_t, ((uint8_t *)&t131 + 1), t130);
            F.ret = t131;
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld14_1;
        }
        gm_b16_8 t132 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l27) + 8));
        gm_l23 = t132;
        {
            gm_b16_8 t133 = gm_l23;
            gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
            gm_b16_8 t135 = GM_LD(gm_b16_8, ((uint8_t *)&t134));
            gm_t6j6smj7qoctu t136;
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 0), t133);
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 16), t135);
            gm_l24 = t136;
        }
        {
            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
            gm_b16_8 t138 = GM_LD(gm_b16_8, ((uint8_t *)&t137));
            void * t139 = (void *)((uint8_t *)&gm_l24);
            void * t140 = (void *)((uint8_t *)&F.l14);
            gm_b16_8 t141 = gm_l3;
            gm_b16_8 t142 = gm_l4;
            uint64_t t143 = gm_l9;
            gm_th2bqc58ss467 t144 = GM_LD(gm_th2bqc58ss467, (((uint8_t *)a2) + 120));
            gm_th2lqbo77pvsc t145;
            memset(&t145, 0, sizeof t145);
            void * t146 = gm_l6;
            gm_t9qkh0rsooc8d t147;
            GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)1ULL));
            gm_b0_1 t148 = gm_f_run_all_fj42v4f((void *)NULL, cx, NULL, t138, t147, t139, t140, t141, t142, t143, t144, &t145, t146);
            if (gm_unw.kind) {
                goto gm_ld14_1;
            }
        }
    }
    {
        {
            gm_t2cmv53p8kr8d t151 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt149;
            }
            gm_t2cmv53p8kr8d t152 = t151;
            gm_node wn153 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t152, .hctx = cx, .with_frame = &F.h, .with_label = 2, .result = (void *)&F.w2, .fw = NULL, .next = cx};
            gm_b16_8 t156 = gm_l22;
            gm_ttln0d0hd70en t157 = gm_f_remove_all_h0k1qkh_sb9n84p((void *)NULL, (&wn153), NULL, t156);
            if (gm_unw.kind) {
                goto gm_ll155;
            }
        }
        goto gm_ls158;
gm_ll155:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 2) {
        gm_unw.kind = GM_NONE; goto we154; }
        goto gm_lt149;
gm_ls158:;
gm_lb150:;
we154:;
        goto gm_ls159;
gm_lt149:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_srcrq1gl2e1lsg5, 203, 11);
gm_ls159:;
    }
    goto gm_ls160;
gm_ld14_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        {
            gm_t2cmv53p8kr8d t163 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt161;
            }
            gm_t2cmv53p8kr8d t164 = t163;
            gm_node wn165 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t164, .hctx = cx, .with_frame = &F.h, .with_label = 2, .result = (void *)&F.w2, .fw = NULL, .next = cx};
            gm_b16_8 t168 = gm_l22;
            gm_ttln0d0hd70en t169 = gm_f_remove_all_h0k1qkh_sb9n84p((void *)NULL, (&wn165), NULL, t168);
            if (gm_unw.kind) {
                goto gm_ll167;
            }
        }
        goto gm_ls170;
gm_ll167:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 2) {
        gm_unw.kind = GM_NONE; goto we166; }
        goto gm_lt161;
gm_ls170:;
gm_lb162:;
we166:;
        goto gm_ls171;
gm_lt161:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_srcrq1gl2e1lsg5, 203, 11);
gm_ls171:;
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls160:;
gm_lb1:;
    gm_tk5oh6c9vhlab t172;
    GM_ST(uint8_t, (uint8_t *)&t172 + 1, 0);
    ((uint8_t *)&t172)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t172 + 1), GM_ZERO(gm_b0_1));
    F.ret = t172;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tk5oh6c9vhlab gm_f_run_interp_tests_hdiaknr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_b16_8 a3, gm_b16_8 a4, uint8_t a5, void * a6) {
    struct gm_fr_run_interp_tests_hdiaknr F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* input */
    gm_b16_8 gm_l3; /* cases */
    gm_b16_8 gm_l4; /* chosen */
    uint8_t gm_l5; /* bench */
    void * gm_l6; /* report */
    gm_b16_8 gm_l7; /* args */
    uint64_t gm_l9; /* jobs */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint32_t gm_l20; /* e */
    gm_b16_8 gm_l22; /* dir */
    gm_b16_8 gm_l23; /* native_cmd */
    gm_t6j6smj7qoctu gm_l24; /* fallback */
    GM_STACK_CHECK(&F, 3673u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_b16_8 gm_l25;
    gm_t5uv522f0p612 gm_l26;
    gm_t5b1mch1fecuc gm_l27;
    {
        gm_node *pn15 = gm_find(cx, 621690230);
        if (!pn15) gm_trap("no handler installed for effect `Env`", gm_srcrq1gl2e1lsg5, 171, 13);
        gm_b16_8 t16;
        if (pn15->kind == GM_NATIVE) {
            size_t argn; const void *argp = gm_args(&argn);
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(argp));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(argn));
            t16 = t17;
        } else {
            t16 = ((gm_b16_8 (*)(void *, gm_node *, gm_node *))pn15->clauses[0])(pn15->env, pn15->hctx, pn15);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t16;
        {
            gm_trqfvmjtt4sij t18;
            gm_f_list_epvducg_sso7d0d((void *)&t18, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l8 = t18;
        }
        void * t19 = (void *)((uint8_t *)&F.l8);
        gm_b16_8 t20 = gm_f_executable_lr5dqch_sso7d0d((void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t21 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t22 = (void *)((uint8_t *)&F.l8);
        void * t23 = GM_LD(void *, ((uint8_t *)&gm_l7));
        uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t24, gm_srcrq1gl2e1lsg5, 174, 14);
        gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t23) + (uintptr_t)((uint64_t)1ULL) * 16));
        gm_b0_1 t26 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t22, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t27 = (void *)((uint8_t *)&F.l8);
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_sdv4asmg9feh5));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(11));
        gm_b0_1 t29 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t30 = (void *)((uint8_t *)&F.l8);
        void * t31 = GM_LD(void *, ((uint8_t *)&gm_l7));
        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
        uint64_t t33 = (uintptr_t)((uint64_t)2ULL);
        uint64_t t34 = (uintptr_t)t32;
        if (t33 > t34 || t34 > (uintptr_t)t32) gm_trap_slice(t33, t34, t32, gm_srcrq1gl2e1lsg5, 176, 16);
        uint64_t t35 = ((uintptr_t)t32) - (uintptr_t)((uint64_t)2ULL);
        gm_b16_8 t36;
        GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t31 + (uintptr_t)((uint64_t)2ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(t35));
        gm_b0_1 t37 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t30, t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t38 = gm_l5;
        if (t38) {
            gm_l9 = ((uint64_t)1ULL);
        } else {
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)a2) + 112));
            gm_l9 = t39;
        }
        {
            gm_trqfvmjtt4sij t40;
            gm_f_list_go2qg0b_sso7d0d((void *)&t40, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l10 = t40;
        }
        gm_b16_8 t41 = gm_l4;
        gm_l11 = t41;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t42 = gm_l12;
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t44 = (t42 < t43);
                if (!t44) {
                    goto gm_lb2;
                }
                {
                    void * t45 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t47 = gm_l12;
                    {
                        {
                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t45) + (uintptr_t)t47 * 8));
                            gm_l13 = t48;
                            void * t49 = (void *)((uint8_t *)&F.l10);
                            void * t50 = gm_l0;
                            void * t51 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t53 = gm_l13;
                            if ((uintptr_t)t53 >= (uintptr_t)(t52)) gm_trap_index((uintptr_t)t53, t52, gm_srcrq1gl2e1lsg5, 179, 46);
                            uint8_t t54 = gm_l5;
                            uint32_t t55 = gm_f_entry_of_si4ihfm_sso7d0d((void *)NULL, cx, NULL, t50, &(*(gm_trog4c0r80oe0 *)(((uint8_t *)t51) + (uintptr_t)t53 * 48)), t54);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t56 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t49, t55);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 179, 5);
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t57 = gm_l12;
                uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t58;
            }
        }
gm_lb2:;
        void * t59 = gm_l0;
        gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
        uint8_t t62 = gm_f_prepare_codegen_4hnlio1_sso7d0d((void *)NULL, cx, NULL, t59, t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t63 = (uint8_t)!t62;
        if (t63) {
            gm_tk5oh6c9vhlab t64;
            ((uint8_t *)&t64)[0] = 1;
            GM_ST(uint8_t, ((uint8_t *)&t64 + 1), ((uint8_t)1ULL));
            F.ret = t64;
            goto gm_fret;
        }
        {
            void * t65 = gm_l0;
            gm_b16_8 t66 = gm_l1;
            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
            gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
            gm_t4f862nh4dv5t t69 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)a2));
            gm_tmmvkmmmc5na7 t70;
            GM_ST(void *, ((uint8_t *)&t70 + 0), t65);
            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 8), t66);
            GM_ST(gm_t4f862nh4dv5t, ((uint8_t *)&t70 + 24), t69);
            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 616), t68);
            F.l14 = t70;
        }
        {
            gm_trqfvmjtt4sij t71;
            gm_f_list_go2qg0b_sso7d0d((void *)&t71, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l15 = t71;
        }
        {
            gm_trqfvmjtt4sij t72;
            gm_f_list_fsi5en1_sso7d0d((void *)&t72, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l16 = t72;
        }
        {
            void * t73 = gm_l0;
            gm_taes8ijeapj5t t74;
            gm_f_prog_dsf83jn_sso7d0d((void *)&t74, (void *)NULL, cx, NULL, t73);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l17 = t74;
        }
        gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
        gm_l18 = t75;
        gm_l19 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t76 = gm_l19;
                uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint8_t t78 = (t76 < t77);
                if (!t78) {
                    goto gm_lb7;
                }
                {
                    void * t79 = GM_LD(void *, ((uint8_t *)&gm_l18));
                    uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint64_t t81 = gm_l19;
                    {
                        {
                            uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)t79) + (uintptr_t)t81 * 4));
                            gm_l20 = t82;
                            void * t83 = (void *)((uint8_t *)&F.l17);
                            uint32_t t84 = gm_l20;
                            uint8_t t85 = gm_f_needs_native_kvptfrn_sso7d0d((void *)NULL, cx, NULL, t83, t84);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (t85) {
                                void * t86 = (void *)((uint8_t *)&F.l16);
                                uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                gm_tf5srh4mp4b3i t88;
                                GM_ST(uint8_t, (uint8_t *)&t88 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t88 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t88 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t88), t87);
                                ((uint8_t *)&t88)[8] = 1;
                                gm_b0_1 t89 = gm_f_push_s4q134v_sso7d0d((void *)NULL, cx, NULL, t86, t88);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t90 = (void *)((uint8_t *)&F.l15);
                                uint32_t t91 = gm_l20;
                                gm_b0_1 t92 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t90, t91);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t93 = (void *)((uint8_t *)&F.l16);
                                gm_tf5srh4mp4b3i t94;
                                memset(&t94, 0, sizeof t94);
                                gm_b0_1 t95 = gm_f_push_s4q134v_sso7d0d((void *)NULL, cx, NULL, t93, t94);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb10;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 186, 5);
                    }
gm_lb10:;
                }
gm_lb9:;
                uint64_t t96 = gm_l19;
                uint64_t t97 = (uint64_t)((uint64_t)t96 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t97;
            }
        }
gm_lb7:;
        uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
        uint8_t t99 = ((t98 == ((uint64_t)0ULL)));
        if (t99) {
            gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
            gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&t100));
            void * t102 = (void *)((uint8_t *)&F.l14);
            gm_b16_8 t103 = gm_l3;
            gm_b16_8 t104 = gm_l4;
            uint64_t t105 = gm_l9;
            gm_th2bqc58ss467 t106 = GM_LD(gm_th2bqc58ss467, (((uint8_t *)a2) + 120));
            gm_th2lqbo77pvsc t107;
            memset(&t107, 0, sizeof t107);
            void * t108 = gm_l6;
            gm_t9qkh0rsooc8d t109;
            GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)1ULL));
            gm_b0_1 t110 = gm_f_run_all_fj42v4f_sso7d0d((void *)NULL, cx, NULL, t101, t109, ((void *)0), t102, t103, t104, t105, t106, &t107, t108);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tk5oh6c9vhlab t111;
            GM_ST(uint8_t, (uint8_t *)&t111 + 1, 0);
            ((uint8_t *)&t111)[0] = 0;
            GM_ST(gm_b0_1, ((uint8_t *)&t111 + 1), GM_ZERO(gm_b0_1));
            F.ret = t111;
            goto gm_fret;
        }
        GM_UNSPECIFIED(((uint8_t *)&F.l21), 4096);
        {
            gm_b16_8 t112 = gm_f_temp_dir_i6apmsd((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t113 = gm_l5;
            if (t113) {
                gm_b16_8 t114;
                GM_ST(void *, (uint8_t *)&t114, (void *)(gm_shg1pn1r3sjgi));
                GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(12));
                gm_l25 = t114;
            } else {
                gm_b16_8 t115;
                GM_ST(void *, (uint8_t *)&t115, (void *)(gm_s79el5a3kii78));
                GM_ST(uintptr_t, (uint8_t *)&t115 + 8, (uintptr_t)(11));
                gm_l25 = t115;
            }
            gm_b16_8 t116 = gm_l25;
            void * t117 = (void *)((uint8_t *)&F.l21);
            uint64_t t118 = ((uintptr_t)((uint64_t)4096ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t119;
            GM_ST(void *, (uint8_t *)&t119, (void *)(((uint8_t *)t117 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t119 + 8, (uintptr_t)(t118));
            gm_f_make_temp_dir_vi8f88d((void *)&gm_l26, (void *)NULL, cx, NULL, t112, t116, t119);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t120 = (uint8_t)!((((uint8_t *)&gm_l26))[0] != 0);
        if (t120) {
            gm_b16_8 t121 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l26) + 8));
            gm_l22 = t121;
        } else {
            gm_b16_8 t122 = gm_f_temp_dir_i6apmsd((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_svaibtfuu0gf2, 47, gm_srcrq1gl2e1lsg5, 200, 9)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t122) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t122)), GM_LD(uintptr_t, ((uint8_t *)&t122) + 8), gm_srcrq1gl2e1lsg5, 200, 9))) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_s06m3met1mb9v, 2, gm_srcrq1gl2e1lsg5, 200, 9)) {
                goto gm_lad;
            }
            gm_tk5oh6c9vhlab t123;
            ((uint8_t *)&t123)[0] = 1;
            GM_ST(uint8_t, ((uint8_t *)&t123 + 1), ((uint8_t)1ULL));
            F.ret = t123;
            goto gm_fret;
        }
        {
            void * t124 = gm_l0;
            gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
            gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
            gm_b16_8 t127 = gm_l22;
            gm_t4f862nh4dv5t t128 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)a2));
            gm_f_build_tests_mmafq15_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t124, &t128, t126, t127);
            if (gm_unw.kind) {
                goto gm_ld14_1;
            }
        }
        uint8_t t129 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
        if (t129) {
        } else {
            uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 8));
            gm_tk5oh6c9vhlab t131;
            ((uint8_t *)&t131)[0] = 1;
            GM_ST(uint8_t, ((uint8_t *)&t131 + 1), t130);
            F.ret = t131;
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld14_1;
        }
        gm_b16_8 t132 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l27) + 8));
        gm_l23 = t132;
        {
            gm_b16_8 t133 = gm_l23;
            gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
            gm_b16_8 t135 = GM_LD(gm_b16_8, ((uint8_t *)&t134));
            gm_t6j6smj7qoctu t136;
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 0), t133);
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 16), t135);
            gm_l24 = t136;
        }
        {
            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
            gm_b16_8 t138 = GM_LD(gm_b16_8, ((uint8_t *)&t137));
            void * t139 = (void *)((uint8_t *)&gm_l24);
            void * t140 = (void *)((uint8_t *)&F.l14);
            gm_b16_8 t141 = gm_l3;
            gm_b16_8 t142 = gm_l4;
            uint64_t t143 = gm_l9;
            gm_th2bqc58ss467 t144 = GM_LD(gm_th2bqc58ss467, (((uint8_t *)a2) + 120));
            gm_th2lqbo77pvsc t145;
            memset(&t145, 0, sizeof t145);
            void * t146 = gm_l6;
            gm_t9qkh0rsooc8d t147;
            GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)1ULL));
            gm_b0_1 t148 = gm_f_run_all_fj42v4f_sso7d0d((void *)NULL, cx, NULL, t138, t147, t139, t140, t141, t142, t143, t144, &t145, t146);
            if (gm_unw.kind) {
                goto gm_ld14_1;
            }
        }
    }
    {
        {
            gm_t2cmv53p8kr8d t151 = gm_f_cleanup_alloc_6ctj98l_sso7d0d((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt149;
            }
            gm_t2cmv53p8kr8d t152 = t151;
            gm_node wn153 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t152, .hctx = cx, .with_frame = &F.h, .with_label = 2, .result = (void *)&F.w2, .fw = NULL, .next = cx};
            gm_b16_8 t156 = gm_l22;
            gm_ttln0d0hd70en t157 = gm_f_remove_all_h0k1qkh_sb9n84p((void *)NULL, (&wn153), NULL, t156);
            if (gm_unw.kind) {
                goto gm_ll155;
            }
        }
        goto gm_ls158;
gm_ll155:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 2) {
        gm_unw.kind = GM_NONE; goto we154; }
        goto gm_lt149;
gm_ls158:;
gm_lb150:;
we154:;
        goto gm_ls159;
gm_lt149:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_srcrq1gl2e1lsg5, 203, 11);
gm_ls159:;
    }
    goto gm_ls160;
gm_ld14_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        {
            gm_t2cmv53p8kr8d t163 = gm_f_cleanup_alloc_6ctj98l_sso7d0d((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt161;
            }
            gm_t2cmv53p8kr8d t164 = t163;
            gm_node wn165 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t164, .hctx = cx, .with_frame = &F.h, .with_label = 2, .result = (void *)&F.w2, .fw = NULL, .next = cx};
            gm_b16_8 t168 = gm_l22;
            gm_ttln0d0hd70en t169 = gm_f_remove_all_h0k1qkh_sb9n84p((void *)NULL, (&wn165), NULL, t168);
            if (gm_unw.kind) {
                goto gm_ll167;
            }
        }
        goto gm_ls170;
gm_ll167:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 2) {
        gm_unw.kind = GM_NONE; goto we166; }
        goto gm_lt161;
gm_ls170:;
gm_lb162:;
we166:;
        goto gm_ls171;
gm_lt161:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_srcrq1gl2e1lsg5, 203, 11);
gm_ls171:;
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls160:;
gm_lb1:;
    gm_tk5oh6c9vhlab t172;
    GM_ST(uint8_t, (uint8_t *)&t172 + 1, 0);
    ((uint8_t *)&t172)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t172 + 1), GM_ZERO(gm_b0_1));
    F.ret = t172;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tk5oh6c9vhlab gm_f_run_native_ije4jng(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, gm_b16_8 a3, uint8_t a4, void * a5, void * a6) {
    struct gm_fr_run_native_ije4jng F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l2; /* cases */
    gm_b16_8 gm_l3; /* chosen */
    uint8_t gm_l4; /* bench */
    void * gm_l5; /* report */
    void * gm_l6; /* cover */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    gm_b16_8 gm_l12; /* dir */
    void * gm_l13; /* c */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint32_t gm_l17; /* f */
    gm_b16_8 gm_l18; /* cmd */
    uint64_t gm_l19; /* jobs */
    gm_th2lqbo77pvsc gm_l20; /* cover_dir */
    void * gm_l21; /* c */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* j */
    gm_b16_8 gm_l25; /* text */
    GM_STACK_CHECK(&F, 2013u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_b16_8 gm_l26;
    gm_t5uv522f0p612 gm_l27;
    gm_t5b1mch1fecuc gm_l28;
    uint8_t gm_l29;
    gm_t5uv522f0p612 gm_l30;
    {
        {
            gm_trqfvmjtt4sij t27;
            gm_f_list_go2qg0b((void *)&t27, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l7 = t27;
        }
        gm_b16_8 t28 = gm_l3;
        gm_l8 = t28;
        gm_l9 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t29 = gm_l9;
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t31 = (t29 < t30);
                if (!t31) {
                    goto gm_lb2;
                }
                {
                    void * t32 = GM_LD(void *, ((uint8_t *)&gm_l8));
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint64_t t34 = gm_l9;
                    {
                        {
                            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)t32) + (uintptr_t)t34 * 8));
                            gm_l10 = t35;
                            void * t36 = (void *)((uint8_t *)&F.l7);
                            void * t37 = gm_l0;
                            void * t38 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t40 = gm_l10;
                            if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_srcrq1gl2e1lsg5, 110, 48);
                            uint8_t t41 = gm_l4;
                            uint32_t t42 = gm_f_entry_of_si4ihfm((void *)NULL, cx, NULL, t37, &(*(gm_trog4c0r80oe0 *)(((uint8_t *)t38) + (uintptr_t)t40 * 48)), t41);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t43 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t36, t42);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 110, 5);
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t44 = gm_l9;
                uint64_t t45 = (uint64_t)((uint64_t)t44 + (uint64_t)((uint64_t)1ULL));
                gm_l9 = t45;
            }
        }
gm_lb2:;
        GM_UNSPECIFIED(((uint8_t *)&F.l11), 4096);
        {
            gm_b16_8 t46 = gm_f_temp_dir_i6apmsd((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t47 = gm_l4;
            if (t47) {
                gm_b16_8 t48;
                GM_ST(void *, (uint8_t *)&t48, (void *)(gm_shg1pn1r3sjgi));
                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(12));
                gm_l26 = t48;
            } else {
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(gm_s79el5a3kii78));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(11));
                gm_l26 = t49;
            }
            gm_b16_8 t50 = gm_l26;
            void * t51 = (void *)((uint8_t *)&F.l11);
            uint64_t t52 = ((uintptr_t)((uint64_t)4096ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t53;
            GM_ST(void *, (uint8_t *)&t53, (void *)(((uint8_t *)t51 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(t52));
            gm_f_make_temp_dir_vi8f88d((void *)&gm_l27, (void *)NULL, cx, NULL, t46, t50, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t54 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
        if (t54) {
            gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l27) + 8));
            gm_l12 = t55;
        } else {
            gm_b16_8 t56 = gm_f_temp_dir_i6apmsd((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_svaibtfuu0gf2, 47, gm_srcrq1gl2e1lsg5, 113, 9)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t56) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t56)), GM_LD(uintptr_t, ((uint8_t *)&t56) + 8), gm_srcrq1gl2e1lsg5, 113, 9))) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_s06m3met1mb9v, 2, gm_srcrq1gl2e1lsg5, 113, 9)) {
                goto gm_lad;
            }
            gm_tk5oh6c9vhlab t57;
            ((uint8_t *)&t57)[0] = 1;
            GM_ST(uint8_t, ((uint8_t *)&t57 + 1), ((uint8_t)1ULL));
            F.ret = t57;
            goto gm_fret;
        }
        {
            {
                uint8_t t58 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
                if (!t58) {
                    goto gm_lb9;
                }
                void * t59 = GM_LD(void *, ((uint8_t *)&gm_l6));
                gm_l13 = t59;
                {
                    gm_trqfvmjtt4sij t60;
                    gm_f_list_go2qg0b((void *)&t60, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_ld26_1;
                    }
                    F.l14 = t60;
                }
                void * t61 = (void *)((uint8_t *)&F.l14);
                gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                gm_b0_1 t64 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t61, t63);
                if (gm_unw.kind) {
                    goto gm_ld26_1;
                }
                void * t65 = gm_l0;
                gm_b16_8 t66 = GM_LD(gm_b16_8, (((uint8_t *)t65) + 1032));
                gm_l15 = t66;
                gm_l16 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t67 = gm_l16;
                        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        uint8_t t69 = (t67 < t68);
                        if (!t69) {
                            goto gm_lb10;
                        }
                        {
                            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t72 = gm_l16;
                            {
                                {
                                    uint32_t t73 = GM_LD(uint32_t, (((uint8_t *)t70) + (uintptr_t)t72 * 4));
                                    gm_l17 = t73;
                                    uint32_t t74 = gm_l17;
                                    gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                    uint8_t t76 = 0;
                                    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t75) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t75))) + i * 4, ((uint8_t *)&t74))) { t76 = 1; break; }
                                    uint8_t t77 = (uint8_t)(!t76);
                                    if (t77) {
                                        void * t78 = (void *)((uint8_t *)&F.l14);
                                        uint32_t t79 = gm_l17;
                                        gm_b0_1 t80 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t78, t79);
                                        if (gm_unw.kind) {
                                            goto gm_ld26_1;
                                        }
                                    }
                                    goto gm_lb13;
                                }
gm_lb14:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 121, 9);
                            }
gm_lb13:;
                        }
gm_lb12:;
                        uint64_t t81 = gm_l16;
                        uint64_t t82 = (uint64_t)((uint64_t)t81 + (uint64_t)((uint64_t)1ULL));
                        gm_l16 = t82;
                    }
                }
gm_lb10:;
                void * t83 = gm_l0;
                gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
                uint8_t t86 = gm_f_prepare_codegen_4hnlio1((void *)NULL, cx, NULL, t83, t85);
                if (gm_unw.kind) {
                    goto gm_ld26_1;
                }
                uint8_t t87 = (uint8_t)!t86;
                if (t87) {
                    gm_tk5oh6c9vhlab t88;
                    ((uint8_t *)&t88)[0] = 1;
                    GM_ST(uint8_t, ((uint8_t *)&t88 + 1), ((uint8_t)1ULL));
                    F.ret = t88;
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld26_1;
                }
                {
                    void * t89 = gm_l13;
                    void * t90 = gm_l0;
                    void * t91 = gm_l13;
                    void * t92 = (void *)((uint8_t *)t91);
                    gm_tin97tt4ud0s1 t93;
                    gm_f_instrument_mk8clvl((void *)&t93, (void *)NULL, cx, NULL, t90, t92);
                    if (gm_unw.kind) {
                        goto gm_ld26_1;
                    }
                    GM_ST(gm_tin97tt4ud0s1, (((uint8_t *)t89) + 32), t93);
                }
                goto gm_lb8;
            }
gm_lb9:;
        }
gm_lb8:;
        {
            void * t94 = gm_l0;
            gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
            gm_b16_8 t97 = gm_l12;
            gm_t4f862nh4dv5t t98 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)a1));
            gm_f_build_tests_mmafq15((void *)&gm_l28, (void *)NULL, cx, NULL, t94, &t98, t96, t97);
            if (gm_unw.kind) {
                goto gm_ld26_1;
            }
        }
        uint8_t t99 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
        if (t99) {
        } else {
            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 8));
            gm_tk5oh6c9vhlab t101;
            ((uint8_t *)&t101)[0] = 1;
            GM_ST(uint8_t, ((uint8_t *)&t101 + 1), t100);
            F.ret = t101;
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld26_1;
        }
        gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l28) + 8));
        gm_l18 = t102;
        uint8_t t103 = gm_l4;
        if (t103) {
            gm_l19 = ((uint64_t)1ULL);
        } else {
            uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)a1) + 112));
            gm_l19 = t104;
        }
        {
            {
                uint8_t t105 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
                if (t105) {
                    goto gm_lb16;
                }
                gm_l29 = ((uint8_t)0);
                goto gm_lb15;
            }
gm_lb16:;
            {
                gm_l29 = ((uint8_t)1);
                goto gm_lb15;
            }
gm_lb17:;
            gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 129, 29);
        }
gm_lb15:;
        uint8_t t106 = gm_l29;
        if (t106) {
            gm_b16_8 t107 = gm_l12;
            GM_ST(uint8_t, (uint8_t *)&gm_l20 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l20 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l20 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l20), t107);
            ((uint8_t *)&gm_l20)[16] = 1;
        } else {
            memset(&gm_l20, 0, sizeof gm_l20);
        }
        {
            gm_b16_8 t108 = gm_l18;
            gm_b16_8 t109 = gm_l2;
            gm_b16_8 t110 = gm_l3;
            uint64_t t111 = gm_l19;
            gm_th2bqc58ss467 t112 = GM_LD(gm_th2bqc58ss467, (((uint8_t *)a1) + 120));
            void * t113 = gm_l5;
            gm_t9qkh0rsooc8d t114;
            GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)0ULL));
            gm_b0_1 t115 = gm_f_run_all_fj42v4f((void *)NULL, cx, NULL, t108, t114, ((void *)0), ((void *)0), t109, t110, t111, t112, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l20)), t113);
            if (gm_unw.kind) {
                goto gm_ld26_1;
            }
        }
        {
            {
                uint8_t t116 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
                if (!t116) {
                    goto gm_lb19;
                }
                void * t117 = GM_LD(void *, ((uint8_t *)&gm_l6));
                gm_l21 = t117;
                gm_l23 = ((uint64_t)0ULL);
                uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                gm_l22 = t118;
                {
                    for (;;) {
                        uint64_t t119 = gm_l23;
                        uint64_t t120 = gm_l22;
                        uint8_t t121 = (t119 < t120);
                        if (!t121) {
                            goto gm_lb20;
                        }
                        {
                            {
                                {
                                    uint64_t t122 = gm_l23;
                                    gm_l24 = t122;
                                    gm_b16_8 t123 = gm_l12;
                                    uint64_t t124 = gm_l24;
                                    gm_b16_8 t125 = gm_f_cover_file_bhhubi9((void *)NULL, cx, NULL, t123, t124);
                                    if (gm_unw.kind) {
                                        goto gm_ld26_1;
                                    }
                                    gm_f_read_all_r9rh9qd((void *)&gm_l30, (void *)NULL, cx, NULL, t125);
                                    if (gm_unw.kind) {
                                        goto gm_ld26_1;
                                    }
                                    uint8_t t126 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                                    if (t126) {
                                        gm_b16_8 t127 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l30) + 8));
                                        gm_l25 = t127;
                                    } else {
                                        goto gm_lb22;
                                    }
                                    void * t128 = gm_l21;
                                    void * t129 = (void *)(((uint8_t *)t128) + 72);
                                    gm_b16_8 t130 = gm_l25;
                                    gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&t130));
                                    gm_b0_1 t132 = gm_f_add_counts_hprtdd9((void *)NULL, cx, NULL, t129, t131);
                                    if (gm_unw.kind) {
                                        goto gm_ld26_1;
                                    }
                                    goto gm_lb23;
                                }
gm_lb24:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 132, 9);
                            }
gm_lb23:;
                        }
gm_lb22:;
                        uint64_t t133 = gm_l23;
                        uint64_t t134 = (uint64_t)((uint64_t)t133 + (uint64_t)((uint64_t)1ULL));
                        gm_l23 = t134;
                    }
                }
gm_lb20:;
                goto gm_lb18;
            }
gm_lb19:;
        }
gm_lb18:;
    }
    {
        {
            gm_t2cmv53p8kr8d t137 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt135;
            }
            gm_t2cmv53p8kr8d t138 = t137;
            gm_node wn139 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t138, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            gm_b16_8 t142 = gm_l12;
            gm_ttln0d0hd70en t143 = gm_f_remove_all_h0k1qkh_sb9n84p((void *)NULL, (&wn139), NULL, t142);
            if (gm_unw.kind) {
                goto gm_ll141;
            }
        }
        goto gm_ls144;
gm_ll141:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
        gm_unw.kind = GM_NONE; goto we140; }
        goto gm_lt135;
gm_ls144:;
gm_lb136:;
we140:;
        goto gm_ls145;
gm_lt135:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_srcrq1gl2e1lsg5, 116, 11);
gm_ls145:;
    }
    goto gm_ls146;
gm_ld26_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        {
            gm_t2cmv53p8kr8d t149 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt147;
            }
            gm_t2cmv53p8kr8d t150 = t149;
            gm_node wn151 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t150, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            gm_b16_8 t154 = gm_l12;
            gm_ttln0d0hd70en t155 = gm_f_remove_all_h0k1qkh_sb9n84p((void *)NULL, (&wn151), NULL, t154);
            if (gm_unw.kind) {
                goto gm_ll153;
            }
        }
        goto gm_ls156;
gm_ll153:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
        gm_unw.kind = GM_NONE; goto we152; }
        goto gm_lt147;
gm_ls156:;
gm_lb148:;
we152:;
        goto gm_ls157;
gm_lt147:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_srcrq1gl2e1lsg5, 116, 11);
gm_ls157:;
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls146:;
gm_lb1:;
    gm_tk5oh6c9vhlab t158;
    GM_ST(uint8_t, (uint8_t *)&t158 + 1, 0);
    ((uint8_t *)&t158)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t158 + 1), GM_ZERO(gm_b0_1));
    F.ret = t158;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tk5oh6c9vhlab gm_f_run_native_ije4jng_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, gm_b16_8 a3, uint8_t a4, void * a5, void * a6) {
    struct gm_fr_run_native_ije4jng F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l2; /* cases */
    gm_b16_8 gm_l3; /* chosen */
    uint8_t gm_l4; /* bench */
    void * gm_l5; /* report */
    void * gm_l6; /* cover */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    gm_b16_8 gm_l12; /* dir */
    void * gm_l13; /* c */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint32_t gm_l17; /* f */
    gm_b16_8 gm_l18; /* cmd */
    uint64_t gm_l19; /* jobs */
    gm_th2lqbo77pvsc gm_l20; /* cover_dir */
    void * gm_l21; /* c */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* j */
    gm_b16_8 gm_l25; /* text */
    GM_STACK_CHECK(&F, 2013u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_b16_8 gm_l26;
    gm_t5uv522f0p612 gm_l27;
    gm_t5b1mch1fecuc gm_l28;
    uint8_t gm_l29;
    gm_t5uv522f0p612 gm_l30;
    {
        {
            gm_trqfvmjtt4sij t27;
            gm_f_list_go2qg0b_sso7d0d((void *)&t27, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l7 = t27;
        }
        gm_b16_8 t28 = gm_l3;
        gm_l8 = t28;
        gm_l9 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t29 = gm_l9;
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t31 = (t29 < t30);
                if (!t31) {
                    goto gm_lb2;
                }
                {
                    void * t32 = GM_LD(void *, ((uint8_t *)&gm_l8));
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint64_t t34 = gm_l9;
                    {
                        {
                            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)t32) + (uintptr_t)t34 * 8));
                            gm_l10 = t35;
                            void * t36 = (void *)((uint8_t *)&F.l7);
                            void * t37 = gm_l0;
                            void * t38 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t40 = gm_l10;
                            if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_srcrq1gl2e1lsg5, 110, 48);
                            uint8_t t41 = gm_l4;
                            uint32_t t42 = gm_f_entry_of_si4ihfm_sso7d0d((void *)NULL, cx, NULL, t37, &(*(gm_trog4c0r80oe0 *)(((uint8_t *)t38) + (uintptr_t)t40 * 48)), t41);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t43 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t36, t42);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 110, 5);
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t44 = gm_l9;
                uint64_t t45 = (uint64_t)((uint64_t)t44 + (uint64_t)((uint64_t)1ULL));
                gm_l9 = t45;
            }
        }
gm_lb2:;
        GM_UNSPECIFIED(((uint8_t *)&F.l11), 4096);
        {
            gm_b16_8 t46 = gm_f_temp_dir_i6apmsd((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t47 = gm_l4;
            if (t47) {
                gm_b16_8 t48;
                GM_ST(void *, (uint8_t *)&t48, (void *)(gm_shg1pn1r3sjgi));
                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(12));
                gm_l26 = t48;
            } else {
                gm_b16_8 t49;
                GM_ST(void *, (uint8_t *)&t49, (void *)(gm_s79el5a3kii78));
                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(11));
                gm_l26 = t49;
            }
            gm_b16_8 t50 = gm_l26;
            void * t51 = (void *)((uint8_t *)&F.l11);
            uint64_t t52 = ((uintptr_t)((uint64_t)4096ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t53;
            GM_ST(void *, (uint8_t *)&t53, (void *)(((uint8_t *)t51 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(t52));
            gm_f_make_temp_dir_vi8f88d((void *)&gm_l27, (void *)NULL, cx, NULL, t46, t50, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t54 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
        if (t54) {
            gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l27) + 8));
            gm_l12 = t55;
        } else {
            gm_b16_8 t56 = gm_f_temp_dir_i6apmsd((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_svaibtfuu0gf2, 47, gm_srcrq1gl2e1lsg5, 113, 9)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t56) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t56)), GM_LD(uintptr_t, ((uint8_t *)&t56) + 8), gm_srcrq1gl2e1lsg5, 113, 9))) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_s06m3met1mb9v, 2, gm_srcrq1gl2e1lsg5, 113, 9)) {
                goto gm_lad;
            }
            gm_tk5oh6c9vhlab t57;
            ((uint8_t *)&t57)[0] = 1;
            GM_ST(uint8_t, ((uint8_t *)&t57 + 1), ((uint8_t)1ULL));
            F.ret = t57;
            goto gm_fret;
        }
        {
            {
                uint8_t t58 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
                if (!t58) {
                    goto gm_lb9;
                }
                void * t59 = GM_LD(void *, ((uint8_t *)&gm_l6));
                gm_l13 = t59;
                {
                    gm_trqfvmjtt4sij t60;
                    gm_f_list_go2qg0b_sso7d0d((void *)&t60, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_ld26_1;
                    }
                    F.l14 = t60;
                }
                void * t61 = (void *)((uint8_t *)&F.l14);
                gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                gm_b0_1 t64 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t61, t63);
                if (gm_unw.kind) {
                    goto gm_ld26_1;
                }
                void * t65 = gm_l0;
                gm_b16_8 t66 = GM_LD(gm_b16_8, (((uint8_t *)t65) + 1032));
                gm_l15 = t66;
                gm_l16 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t67 = gm_l16;
                        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        uint8_t t69 = (t67 < t68);
                        if (!t69) {
                            goto gm_lb10;
                        }
                        {
                            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t72 = gm_l16;
                            {
                                {
                                    uint32_t t73 = GM_LD(uint32_t, (((uint8_t *)t70) + (uintptr_t)t72 * 4));
                                    gm_l17 = t73;
                                    uint32_t t74 = gm_l17;
                                    gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                    uint8_t t76 = 0;
                                    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t75) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t75))) + i * 4, ((uint8_t *)&t74))) { t76 = 1; break; }
                                    uint8_t t77 = (uint8_t)(!t76);
                                    if (t77) {
                                        void * t78 = (void *)((uint8_t *)&F.l14);
                                        uint32_t t79 = gm_l17;
                                        gm_b0_1 t80 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t78, t79);
                                        if (gm_unw.kind) {
                                            goto gm_ld26_1;
                                        }
                                    }
                                    goto gm_lb13;
                                }
gm_lb14:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 121, 9);
                            }
gm_lb13:;
                        }
gm_lb12:;
                        uint64_t t81 = gm_l16;
                        uint64_t t82 = (uint64_t)((uint64_t)t81 + (uint64_t)((uint64_t)1ULL));
                        gm_l16 = t82;
                    }
                }
gm_lb10:;
                void * t83 = gm_l0;
                gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
                uint8_t t86 = gm_f_prepare_codegen_4hnlio1_sso7d0d((void *)NULL, cx, NULL, t83, t85);
                if (gm_unw.kind) {
                    goto gm_ld26_1;
                }
                uint8_t t87 = (uint8_t)!t86;
                if (t87) {
                    gm_tk5oh6c9vhlab t88;
                    ((uint8_t *)&t88)[0] = 1;
                    GM_ST(uint8_t, ((uint8_t *)&t88 + 1), ((uint8_t)1ULL));
                    F.ret = t88;
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld26_1;
                }
                {
                    void * t89 = gm_l13;
                    void * t90 = gm_l0;
                    void * t91 = gm_l13;
                    void * t92 = (void *)((uint8_t *)t91);
                    gm_tin97tt4ud0s1 t93;
                    gm_f_instrument_mk8clvl_sso7d0d((void *)&t93, (void *)NULL, cx, NULL, t90, t92);
                    if (gm_unw.kind) {
                        goto gm_ld26_1;
                    }
                    GM_ST(gm_tin97tt4ud0s1, (((uint8_t *)t89) + 32), t93);
                }
                goto gm_lb8;
            }
gm_lb9:;
        }
gm_lb8:;
        {
            void * t94 = gm_l0;
            gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
            gm_b16_8 t97 = gm_l12;
            gm_t4f862nh4dv5t t98 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)a1));
            gm_f_build_tests_mmafq15_sso7d0d((void *)&gm_l28, (void *)NULL, cx, NULL, t94, &t98, t96, t97);
            if (gm_unw.kind) {
                goto gm_ld26_1;
            }
        }
        uint8_t t99 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
        if (t99) {
        } else {
            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 8));
            gm_tk5oh6c9vhlab t101;
            ((uint8_t *)&t101)[0] = 1;
            GM_ST(uint8_t, ((uint8_t *)&t101 + 1), t100);
            F.ret = t101;
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld26_1;
        }
        gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l28) + 8));
        gm_l18 = t102;
        uint8_t t103 = gm_l4;
        if (t103) {
            gm_l19 = ((uint64_t)1ULL);
        } else {
            uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)a1) + 112));
            gm_l19 = t104;
        }
        {
            {
                uint8_t t105 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
                if (t105) {
                    goto gm_lb16;
                }
                gm_l29 = ((uint8_t)0);
                goto gm_lb15;
            }
gm_lb16:;
            {
                gm_l29 = ((uint8_t)1);
                goto gm_lb15;
            }
gm_lb17:;
            gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 129, 29);
        }
gm_lb15:;
        uint8_t t106 = gm_l29;
        if (t106) {
            gm_b16_8 t107 = gm_l12;
            GM_ST(uint8_t, (uint8_t *)&gm_l20 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l20 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l20 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l20), t107);
            ((uint8_t *)&gm_l20)[16] = 1;
        } else {
            memset(&gm_l20, 0, sizeof gm_l20);
        }
        {
            gm_b16_8 t108 = gm_l18;
            gm_b16_8 t109 = gm_l2;
            gm_b16_8 t110 = gm_l3;
            uint64_t t111 = gm_l19;
            gm_th2bqc58ss467 t112 = GM_LD(gm_th2bqc58ss467, (((uint8_t *)a1) + 120));
            void * t113 = gm_l5;
            gm_t9qkh0rsooc8d t114;
            GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)0ULL));
            gm_b0_1 t115 = gm_f_run_all_fj42v4f_sso7d0d((void *)NULL, cx, NULL, t108, t114, ((void *)0), ((void *)0), t109, t110, t111, t112, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l20)), t113);
            if (gm_unw.kind) {
                goto gm_ld26_1;
            }
        }
        {
            {
                uint8_t t116 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
                if (!t116) {
                    goto gm_lb19;
                }
                void * t117 = GM_LD(void *, ((uint8_t *)&gm_l6));
                gm_l21 = t117;
                gm_l23 = ((uint64_t)0ULL);
                uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                gm_l22 = t118;
                {
                    for (;;) {
                        uint64_t t119 = gm_l23;
                        uint64_t t120 = gm_l22;
                        uint8_t t121 = (t119 < t120);
                        if (!t121) {
                            goto gm_lb20;
                        }
                        {
                            {
                                {
                                    uint64_t t122 = gm_l23;
                                    gm_l24 = t122;
                                    gm_b16_8 t123 = gm_l12;
                                    uint64_t t124 = gm_l24;
                                    gm_b16_8 t125 = gm_f_cover_file_bhhubi9_sso7d0d((void *)NULL, cx, NULL, t123, t124);
                                    if (gm_unw.kind) {
                                        goto gm_ld26_1;
                                    }
                                    gm_f_read_all_r9rh9qd_sso7d0d((void *)&gm_l30, (void *)NULL, cx, NULL, t125);
                                    if (gm_unw.kind) {
                                        goto gm_ld26_1;
                                    }
                                    uint8_t t126 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                                    if (t126) {
                                        gm_b16_8 t127 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l30) + 8));
                                        gm_l25 = t127;
                                    } else {
                                        goto gm_lb22;
                                    }
                                    void * t128 = gm_l21;
                                    void * t129 = (void *)(((uint8_t *)t128) + 72);
                                    gm_b16_8 t130 = gm_l25;
                                    gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&t130));
                                    gm_b0_1 t132 = gm_f_add_counts_hprtdd9_sso7d0d((void *)NULL, cx, NULL, t129, t131);
                                    if (gm_unw.kind) {
                                        goto gm_ld26_1;
                                    }
                                    goto gm_lb23;
                                }
gm_lb24:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrq1gl2e1lsg5, 132, 9);
                            }
gm_lb23:;
                        }
gm_lb22:;
                        uint64_t t133 = gm_l23;
                        uint64_t t134 = (uint64_t)((uint64_t)t133 + (uint64_t)((uint64_t)1ULL));
                        gm_l23 = t134;
                    }
                }
gm_lb20:;
                goto gm_lb18;
            }
gm_lb19:;
        }
gm_lb18:;
    }
    {
        {
            gm_t2cmv53p8kr8d t137 = gm_f_cleanup_alloc_6ctj98l_sso7d0d((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt135;
            }
            gm_t2cmv53p8kr8d t138 = t137;
            gm_node wn139 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t138, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            gm_b16_8 t142 = gm_l12;
            gm_ttln0d0hd70en t143 = gm_f_remove_all_h0k1qkh_sb9n84p((void *)NULL, (&wn139), NULL, t142);
            if (gm_unw.kind) {
                goto gm_ll141;
            }
        }
        goto gm_ls144;
gm_ll141:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
        gm_unw.kind = GM_NONE; goto we140; }
        goto gm_lt135;
gm_ls144:;
gm_lb136:;
we140:;
        goto gm_ls145;
gm_lt135:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_srcrq1gl2e1lsg5, 116, 11);
gm_ls145:;
    }
    goto gm_ls146;
gm_ld26_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        {
            gm_t2cmv53p8kr8d t149 = gm_f_cleanup_alloc_6ctj98l_sso7d0d((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt147;
            }
            gm_t2cmv53p8kr8d t150 = t149;
            gm_node wn151 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t150, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            gm_b16_8 t154 = gm_l12;
            gm_ttln0d0hd70en t155 = gm_f_remove_all_h0k1qkh_sb9n84p((void *)NULL, (&wn151), NULL, t154);
            if (gm_unw.kind) {
                goto gm_ll153;
            }
        }
        goto gm_ls156;
gm_ll153:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
        gm_unw.kind = GM_NONE; goto we152; }
        goto gm_lt147;
gm_ls156:;
gm_lb148:;
we152:;
        goto gm_ls157;
gm_lt147:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_srcrq1gl2e1lsg5, 116, 11);
gm_ls157:;
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls146:;
gm_lb1:;
    gm_tk5oh6c9vhlab t158;
    GM_ST(uint8_t, (uint8_t *)&t158 + 1, 0);
    ((uint8_t *)&t158)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t158 + 1), GM_ZERO(gm_b0_1));
    F.ret = t158;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_selected_8kh2cc4(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_selected_8kh2cc4_c(gm_trog4c0r80oe0 a0, gm_th2lqbo77pvsc a1) { return gm_f_selected_8kh2cc4(&a0, &a1); }
__attribute__((aligned(4))) void gm_f_worker_s2irjfh(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_worker_s2irjfh F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* j */
    gm_t6did6ki92he6 gm_l2; /* forked */
    GM_STACK_CHECK(&F, 581u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_t3mf58gv9kf3n t8 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_heap_allocator_gihki37());
        gm_t2cmv53p8kr8d t9 = GM_CONV(gm_t2cmv53p8kr8d, gm_f_trapping_6oah7tu(GM_CONV(gm_cs6mnftt383dnt, t8)));
        gm_t2cmv53p8kr8d t10 = t9;
        gm_node wn11 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3vv13rje3f, .env = (void *)&t10, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b0_1 t12 = gm_f_system_io_mcjcl9m();
        gm_b0_1 t13 = GM_ZERO(gm_b0_1);
        gm_node wn14 = {.eff = 1018230276, .kind = GM_DECL, .clauses = gm_hdgeou7r8me4, .env = (void *)&t13, .hctx = (&wn11), .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = (&wn11)};
        gm_node wn15 = {.eff = 1579066750, .kind = GM_DECL, .clauses = gm_hdiro1akhbi4, .env = (void *)&t13, .hctx = (&wn11), .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = (&wn14)};
        gm_node wn16 = {.eff = 1087599154, .kind = GM_DECL, .clauses = gm_hdi89od33hkv, .env = (void *)&t13, .hctx = (&wn11), .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = (&wn15)};
        gm_node wn17 = {.eff = 2126215853, .kind = GM_DECL, .clauses = gm_hd8ateehvhnf, .env = (void *)&t13, .hctx = (&wn11), .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = (&wn16)};
        gm_node wn18 = {.eff = 163658498, .kind = GM_DECL, .clauses = gm_hdg94u71fodk, .env = (void *)&t13, .hctx = (&wn11), .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = (&wn17)};
        gm_node wn19 = {.eff = 2119230, .kind = GM_DECL, .clauses = gm_hd48fi57divu, .env = (void *)&t13, .hctx = (&wn11), .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = (&wn18)};
        gm_b0_1 t20 = gm_f_system_output_eg72lom();
        gm_b0_1 t21 = GM_ZERO(gm_b0_1);
        gm_node wn22 = {.eff = 515083575, .kind = GM_DECL, .clauses = gm_hdu50j4i95ke, .env = (void *)&t21, .hctx = (&wn19), .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = (&wn19)};
        gm_node wn23 = {.eff = 2063121243, .kind = GM_DECL, .clauses = gm_hddfeetqn95b, .env = (void *)&t21, .hctx = (&wn19), .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = (&wn22)};
        {
            for (;;) {
                if (!((uint8_t)1)) {
                    goto gm_lb2;
                }
                {
                    void * t26 = gm_l0;
                    void * t27 = (void *)(((uint8_t *)t26) + 176);
                    gm_f_lock_u5lks01(t27);
                    void * t28 = gm_l0;
                    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 128));
                    gm_l1 = t29;
                    void * t30 = gm_l0;
                    void * t31 = gm_l0;
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 128));
                    uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                    if (o34) gm_trap("integer overflow in `+`", gm_srcrq1gl2e1lsg5, 343, 13);
                    uint64_t t35 = r33;
                    GM_ST(uint64_t, (((uint8_t *)t30) + 128), t35);
                    void * t36 = gm_l0;
                    void * t37 = (void *)(((uint8_t *)t36) + 176);
                    gm_f_unlock_9f1vcl6(t37);
                    uint64_t t38 = gm_l1;
                    void * t39 = gm_l0;
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 120));
                    uint8_t t41 = (t38 >= t40);
                    if (t41) {
                        goto gm_lb2;
                    }
                    {
                        memset(&gm_l2, 0, sizeof gm_l2);
                    }
                    {
                        {
                            void * t42 = gm_l0;
                            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)t42) + 72));
                            if (!t43) {
                                goto gm_lb6;
                            }
                            void * t44 = gm_l0;
                            void * t45 = GM_LD(void *, (((uint8_t *)t44) + 24));
                            uint64_t t46 = gm_l1;
                            uint8_t t47 = gm_f_natively_smocg9v(t45, t46);
                            uint8_t t48 = (uint8_t)!t47;
                            if (!t48) {
                                goto gm_lb6;
                            }
                            void * t49 = gm_l0;
                            uint64_t t50 = gm_l1;
                            gm_tcva7d32r7rjb t51 = GM_CONV(gm_tcva7d32r7rjb, gm_f_ask_fork_fsiu08u(t49, t50));
                            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
                            GM_ST(gm_tcva7d32r7rjb, ((uint8_t *)&gm_l2), t51);
                            ((uint8_t *)&gm_l2)[16] = 1;
                            goto gm_lb5;
                        }
gm_lb6:;
                    }
gm_lb5:;
                    {
                        void * t52 = gm_l0;
                        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)t52));
                        void * t54 = gm_l0;
                        gm_t9qkh0rsooc8d t55 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t54) + 16));
                        void * t56 = gm_l0;
                        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 24));
                        uint64_t t58 = gm_l1;
                        void * t59 = gm_l0;
                        gm_th2bqc58ss467 t60 = GM_LD(gm_th2bqc58ss467, (((uint8_t *)t59) + 32));
                        void * t61 = gm_l0;
                        gm_t6did6ki92he6 t62 = GM_LD(gm_t6did6ki92he6, ((uint8_t *)&gm_l2));
                        gm_th2lqbo77pvsc t63 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)t61) + 48));
                        gm_f_launch_h699ulv((void *)&F.l3, (void *)NULL, (&wn23), NULL, t53, t55, t57, &t62, t58, t60, &t63);
                        if (gm_unw.kind) {
                            goto gm_ll25;
                        }
                    }
                    void * t64 = gm_l0;
                    void * t65 = (void *)(((uint8_t *)t64) + 176);
                    gm_f_lock_u5lks01(t65);
                    {
                        void * t66 = gm_l0;
                        void * t67 = GM_LD(void *, (((uint8_t *)t66) + 136));
                        uint64_t t68 = GM_LD(uint64_t, ((((uint8_t *)t66) + 136) + 8));
                        uint64_t t69 = gm_l1;
                        if ((uintptr_t)t69 >= (uintptr_t)(t68)) gm_trap_index((uintptr_t)t69, t68, gm_srcrq1gl2e1lsg5, 350, 13);
                        gm_tp3p9lj444cp7 t70 = GM_LD(gm_tp3p9lj444cp7, ((uint8_t *)&F.l3));
                        gm_t33ki4t2edp58 t71;
                        GM_ST(uint8_t, (uint8_t *)&t71 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t71 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t71 + 52, 0);
                        GM_ST(gm_tp3p9lj444cp7, ((uint8_t *)&t71), t70);
                        ((uint8_t *)&t71)[48] = 1;
                        GM_ST(gm_t33ki4t2edp58, (((uint8_t *)t67) + (uintptr_t)t69 * 56), t71);
                    }
                    void * t72 = gm_l0;
                    void * t73 = (void *)(((uint8_t *)t72) + 180);
                    gm_f_broadcast_bfak2oh(t73);
                    void * t74 = gm_l0;
                    void * t75 = (void *)(((uint8_t *)t74) + 176);
                    gm_f_unlock_9f1vcl6(t75);
                }
gm_lb4:;
            }
        }
gm_lb2:;
    }
    goto gm_ls76;
gm_ll25:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we24; }
    goto gm_lad;
gm_ls76:;
gm_lb1:;
we24:;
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
