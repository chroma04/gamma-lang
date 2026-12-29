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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c3t36dlh4g5_t;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_b16_8 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_tdgfduqjheqdm;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { gm_tiilmfd16v3fc f0; gm_b16_8 f1; } gm_t1cs2fjnrqap1;
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_tpe1hv3fekn05 v1; } f1; } gm_t4lnf71mruqpt;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { void * f0; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; } gm_tb8ondtf8obk4;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tdgfduqjheqdm) == 64 && _Alignof(gm_tdgfduqjheqdm) == 8 && offsetof(gm_tdgfduqjheqdm, f0) == 0 && offsetof(gm_tdgfduqjheqdm, f1) == 8 && offsetof(gm_tdgfduqjheqdm, f2) == 24 && offsetof(gm_tdgfduqjheqdm, f3) == 40 && offsetof(gm_tdgfduqjheqdm, f4) == 48 && offsetof(gm_tdgfduqjheqdm, f5) == 56, "layout of `FnDef`");
typedef struct { gm_tdgfduqjheqdm f0; uint8_t f1; uint8_t pe[7]; } gm_tdn4erebgflsv;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbgd14esf0jvi v0; } f1; } gm_tgeh6n0c7c8kb;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_trqfvmjtt4sij f1; } gm_tha5675rv512q;
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
typedef struct { gm_tiilmfd16v3fc f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; gm_b16_8 f3; uint8_t f4; uint8_t pe[7]; } gm_tme3qhp89m2de;
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_t1cs2fjnrqap1) == 40 && _Alignof(gm_t1cs2fjnrqap1) == 8 && offsetof(gm_t1cs2fjnrqap1, f0) == 0 && offsetof(gm_t1cs2fjnrqap1, f1) == 24, "layout of `HandlerLit`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t4lnf71mruqpt) == 32 && _Alignof(gm_t4lnf71mruqpt) == 8 && offsetof(gm_t4lnf71mruqpt, f0) == 0 && offsetof(gm_t4lnf71mruqpt, f1) == 8, "layout of `HandlerValue`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tb8ondtf8obk4) == 168 && _Alignof(gm_tb8ondtf8obk4) == 8 && offsetof(gm_tb8ondtf8obk4, f0) == 0 && offsetof(gm_tb8ondtf8obk4, f1) == 8 && offsetof(gm_tb8ondtf8obk4, f2) == 48 && offsetof(gm_tb8ondtf8obk4, f3) == 88 && offsetof(gm_tb8ondtf8obk4, f4) == 128, "layout of `StackAnalysis`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdn4erebgflsv) == 72 && _Alignof(gm_tdn4erebgflsv) == 8 && offsetof(gm_tdn4erebgflsv, f0) == 0 && offsetof(gm_tdn4erebgflsv, f1) == 64, "layout of `?FnDef`");
_Static_assert(sizeof(gm_tgeh6n0c7c8kb) == 40 && _Alignof(gm_tgeh6n0c7c8kb) == 8 && offsetof(gm_tgeh6n0c7c8kb, f0) == 0 && offsetof(gm_tgeh6n0c7c8kb, f1) == 8, "layout of `StackFail`");
_Static_assert(sizeof(gm_tha5675rv512q) == 48 && _Alignof(gm_tha5675rv512q) == 8 && offsetof(gm_tha5675rv512q, f0) == 0 && offsetof(gm_tha5675rv512q, f1) == 8, "layout of `SafeViews`");
typedef struct { gm_tha5675rv512q f0; uint8_t f1; uint8_t pe[7]; } gm_tijr008e33o2m;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tme3qhp89m2de) == 72 && _Alignof(gm_tme3qhp89m2de) == 8 && offsetof(gm_tme3qhp89m2de, f0) == 0 && offsetof(gm_tme3qhp89m2de, f1) == 24 && offsetof(gm_tme3qhp89m2de, f2) == 32 && offsetof(gm_tme3qhp89m2de, f3) == 48 && offsetof(gm_tme3qhp89m2de, f4) == 64, "layout of `HandlerDeclInfo`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tgeh6n0c7c8kb v0; uint64_t v1; } f1; } gm_toabfckqu3onu;
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_tijr008e33o2m) == 56 && _Alignof(gm_tijr008e33o2m) == 8 && offsetof(gm_tijr008e33o2m, f0) == 0 && offsetof(gm_tijr008e33o2m, f1) == 48, "layout of `?StackFrame`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_toabfckqu3onu) == 48 && _Alignof(gm_toabfckqu3onu) == 8 && offsetof(gm_toabfckqu3onu, f0) == 0 && offsetof(gm_toabfckqu3onu, f1) == 8, "layout of `StackFail!u64`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
struct gm_fr_add_label_50fj7vv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_bind_fn_pefln9r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_bound_of_sn02ojm {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_def_of_m512sbu {
    gm_frame h;
    gm_tdgfduqjheqdm l2; /* d */
    gm_tdgfduqjheqdm ret;
};
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fv6i5s8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb_2 {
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
struct gm_fr_empty_slice_laia5g6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_pp58tj3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_uk3cnn9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vndn3a4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_error_89glhjr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_2kurgou {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_fbum4ej {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_845n386 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e79cvtl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h4jcodi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hp1rthv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_koh61mc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_n18n34e {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_t68frbc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_msjtuv4 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_o00nc4s {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_pe70gj7 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s1kpkpr {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vk99g9b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mentions_error_37knu7r {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_pop_d7svgs5 {
    gm_frame h;
    gm_tha5675rv512q l2; /* x */
    gm_tijr008e33o2m ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_12ij5jo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_1mcf4ec {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_9gqhmau {
    gm_frame h;
    gm_tha5675rv512q l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_kiclmcn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_njfep1h {
    gm_frame h;
    gm_t1cs2fjnrqap1 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_pf02nv6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_1jnet6e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5719f1b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_6u2ahnp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8skjmj4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_gjdu58l {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k2r4f5o {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_show_ref_aqt1t7c {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_stack_call_poqmlno {
    gm_frame h;
    gm_tha5675rv512q l8; /* fr */
    gm_tdgfduqjheqdm l9; /* def */
    gm_trqfvmjtt4sij l11; /* bound */
    gm_trqfvmjtt4sij l21; /* saved */
    gm_toabfckqu3onu l22; /* r */
    gm_toabfckqu3onu ret;
};
struct gm_fr_stack_children_dedraea {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* kids */
    gm_b16_8 ret;
};
struct gm_fr_stack_expr_33aekgt {
    gm_frame h;
    gm_tsth9qu1dv0g3 l3; /* callee */
    gm_t710lsrq1m8gk l23; /* w */
    gm_trqfvmjtt4sij l24; /* installed */
    gm_t1cs2fjnrqap1 l30; /* lit */
    gm_tme3qhp89m2de l36; /* info */
    gm_t1cs2fjnrqap1 l40; /* h */
    gm_toabfckqu3onu l47; /* r */
    gm_tha5675rv512q l49; /* top */
    gm_tdgfduqjheqdm l50; /* def */
    gm_toabfckqu3onu ret;
};
struct gm_fr_stack_frame_68512ca {
    gm_frame h;
    gm_tdgfduqjheqdm l5; /* def */
    uint64_t ret;
};
struct gm_fr_stack_perform_soivemm {
    gm_frame h;
    gm_t1cs2fjnrqap1 l8; /* h */
    gm_toabfckqu3onu ret;
};
struct gm_fr_stack_push_expr_bdl56rb {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* bound */
    gm_toabfckqu3onu l4; /* r */
    gm_toabfckqu3onu ret;
};
struct gm_fr_stack_size_0gijrqq {
    gm_frame h;
    gm_tb8ondtf8obk4 l3; /* a */
    gm_toabfckqu3onu l4; /* r */
    gm_trqfvmjtt4sij l7; /* chain */
    gm_tha5675rv512q l10; /* fr */
    gm_t4gut2c9fj1kt l12; /* d */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_stack_target_7vr78v6 {
    gm_frame h;
    gm_tha5675rv512q l6; /* top */
    gm_tha5675rv512q l9; /* top */
    gm_t9805qtonbsag ret;
};
struct gm_fr_truncate_31h1fac {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unsupported_t7lgvp9 {
    gm_frame h;
    gm_b0_1 ret;
};
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_fn_pefln9r(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_fn_pefln9r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_bound_of_sn02ojm(void * a0, uint32_t a1);
__attribute__((aligned(4))) int32_t gm_f_cmp_ref_8ntrqll(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_def_of_m512sbu(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fv6i5s8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jbu9fo3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_laia5g6(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_pp58tj3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_uk3cnn9(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vndn3a4(void);
__attribute__((aligned(4))) uint8_t gm_f_ensure_body_tbtojbv(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint8_t gm_f_ensure_body_tbtojbv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_2kurgou(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_2kurgou_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_fbum4ej(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_845n386(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_845n386_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h4jcodi(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h4jcodi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hp1rthv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hp1rthv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_koh61mc(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_koh61mc_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n18n34e(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n18n34e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t68frbc(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t68frbc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) uint64_t gm_f_frame_cost_oei64tv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) uint64_t gm_f_frame_cost_oei64tv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) void gm_f_get_mk00hfd(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_msjtuv4(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_msjtuv4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_o00nc4s(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_o00nc4s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pe70gj7(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pe70gj7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vk99g9b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vk99g9b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) uint8_t gm_f_mentions_error_37knu7r(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_d7svgs5(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_12ij5jo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_12ij5jo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1mcf4ec(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tb31k5l794t7p a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1mcf4ec_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tb31k5l794t7p a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9gqhmau(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9gqhmau_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_njfep1h(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_njfep1h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1jnet6e(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1jnet6e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6u2ahnp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6u2ahnp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gjdu58l(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gjdu58l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k2r4f5o(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k2r4f5o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_stack_call_poqmlno(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_stack_call_poqmlno_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_stack_children_dedraea(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_stack_children_dedraea_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_stack_expr_33aekgt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_stack_expr_33aekgt_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint64_t gm_f_stack_frame_68512ca(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint64_t gm_f_stack_frame_68512ca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_stack_perform_soivemm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_stack_perform_soivemm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_stack_push_expr_bdl56rb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_stack_push_expr_bdl56rb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, void * a3);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_stack_size_0gijrqq(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_stack_size_0gijrqq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_stack_target_7vr78v6(void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_truncate_31h1fac(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
extern const gm_c3t36dlh4g5_t gm_c3t36dlh4g5[1] __attribute__((aligned(8)));
extern const uint8_t gm_s2sodn6uclrlt[63];
extern const uint8_t gm_s30rt0lbjn52b[19];
extern const uint8_t gm_s9impgj2b5t1c[50];
extern const uint8_t gm_s9jqgpofojve4[35];
extern const uint8_t gm_sdscrog2npict[23];
extern const uint8_t gm_sdsrtcf8ng48d[6];
extern const uint8_t gm_sg0997vvtiund[65];
extern const uint8_t gm_sg9vhq4ehlfsf[18];
extern const uint8_t gm_sig8ahbvm8eb8[10];
extern const uint8_t gm_sne1lgqg4j81f[27];
extern const uint8_t gm_sqa5rf17c57e4[5];
extern const uint8_t gm_squ1rl0dbtrtr[59];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src4tam33qo20j7[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclv0dcbbfhves[];
extern const char gm_srcrgc9bkquf6nr[];
extern const gm_tmpl gm_tpl2kgmgv2ueqo4;
extern const gm_tmpl gm_tpl5qkek6smv4rg;
extern const gm_tmpl gm_tpl9ljuo8s7738q;
extern const gm_tmpl gm_tplaahjt316h1v3;
extern const gm_tmpl gm_tplggs57b0p2or4;
extern const gm_tmpl gm_tpll8q455cp9mhi;
extern const gm_tmpl gm_tplsbqgr9k4itq0;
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
inline __attribute__((aligned(4))) void gm_f_def_of_m512sbu(void *gm_out, void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_def_of_m512sbu F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdn4erebgflsv gm_l3;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = (void *)(((uint8_t *)t4) + 2448);
                uint32_t t6 = gm_l1;
                gm_f_get_mk00hfd((void *)&gm_l3, t5, t6);
            }
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[64] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 64);
            }
            {
                memmove(gm_out, ((uint8_t *)&F.l2), 64);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 496));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 496) + 8));
    uint32_t t11 = gm_l1;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srclv0dcbbfhves, 687, 5);
    memmove(gm_out, (((uint8_t *)t9) + (uintptr_t)t11 * 64), 64);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fv6i5s8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fv6i5s8 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_laia5g6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_laia5g6 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_pp58tj3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_pp58tj3 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_uk3cnn9(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_uk3cnn9 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vndn3a4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vndn3a4 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_2kurgou(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_2kurgou F;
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
        gm_b0_1 t16 = gm_f_regrow_6u2ahnp((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 40)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 40);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_2kurgou_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_2kurgou F;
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
        gm_b0_1 t16 = gm_f_regrow_6u2ahnp_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 40)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 40);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_fbum4ej(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_fbum4ej F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = (void *)((uint8_t *)&((struct gm_fr_stack_children_dedraea *)((&F.h)->up))->l1);
    void * t3 = gm_l0;
    gm_b0_1 t4 = gm_f_push_pf02nv6((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_845n386(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_845n386 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_squ1rl0dbtrtr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplggs57b0p2or4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_845n386_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_845n386 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_squ1rl0dbtrtr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplggs57b0p2or4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_e79cvtl F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sig8ahbvm8eb8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpll8q455cp9mhi), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_e79cvtl F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sig8ahbvm8eb8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpll8q455cp9mhi), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h4jcodi(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h4jcodi F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqa5rf17c57e4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsbqgr9k4itq0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h4jcodi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h4jcodi F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqa5rf17c57e4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsbqgr9k4itq0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hp1rthv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hp1rthv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s30rt0lbjn52b));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplaahjt316h1v3), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hp1rthv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hp1rthv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s30rt0lbjn52b));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplaahjt316h1v3), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_koh61mc(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_koh61mc F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sne1lgqg4j81f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(26));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9ljuo8s7738q), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_koh61mc_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_koh61mc F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sne1lgqg4j81f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(26));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9ljuo8s7738q), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n18n34e(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_n18n34e F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg9vhq4ehlfsf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5qkek6smv4rg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n18n34e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_n18n34e F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg9vhq4ehlfsf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5qkek6smv4rg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t68frbc(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_t68frbc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9jqgpofojve4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(34));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl2kgmgv2ueqo4), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t68frbc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_t68frbc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9jqgpofojve4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(34));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl2kgmgv2ueqo4), t2);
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
inline __attribute__((aligned(4))) void gm_f_list_msjtuv4(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_msjtuv4 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_pp58tj3();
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
inline __attribute__((aligned(4))) void gm_f_list_msjtuv4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_msjtuv4 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_pp58tj3();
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
inline __attribute__((aligned(4))) void gm_f_list_o00nc4s(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_o00nc4s F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vndn3a4();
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
inline __attribute__((aligned(4))) void gm_f_list_o00nc4s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_o00nc4s F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vndn3a4();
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
inline __attribute__((aligned(4))) void gm_f_list_pe70gj7(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_pe70gj7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_laia5g6();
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
inline __attribute__((aligned(4))) void gm_f_list_pe70gj7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_pe70gj7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_laia5g6();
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
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s1kpkpr F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fv6i5s8();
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
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s1kpkpr F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fv6i5s8();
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
inline __attribute__((aligned(4))) void gm_f_list_vk99g9b(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vk99g9b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_uk3cnn9();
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
inline __attribute__((aligned(4))) void gm_f_list_vk99g9b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vk99g9b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_uk3cnn9();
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
inline __attribute__((aligned(4))) uint8_t gm_f_mentions_error_37knu7r(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mentions_error_37knu7r F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 45u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 40));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 40) + 8));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 323, 62);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)4ULL));
    uint8_t t8 = (!(t7 == ((uint8_t)0ULL)));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_d7svgs5(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_d7svgs5 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l1 = t3;
    uint64_t t4 = gm_l1;
    uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
    if (t5) {
        memset(&(*(gm_tijr008e33o2m *)gm_out), 0, sizeof (*(gm_tijr008e33o2m *)gm_out));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
        uint64_t t9 = gm_l1;
        uint64_t x12 = t9;
        uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
        uint64_t t13 = r10;
        if ((uintptr_t)t13 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t13, t8, gm_srcrgc9bkquf6nr, 148, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t13 * 48), 48);
    }
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t15) + 8));
    uint64_t t18 = gm_l1;
    uint64_t x21 = t18;
    uint64_t r19 = (uint64_t)(x21 - ((uint64_t)1ULL)); bool o20 = r19 > x21;
    if (o20) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t22 = r19;
    uint64_t t23 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t24 = (uintptr_t)t22;
    if (t23 > t24 || t24 > (uintptr_t)t17) gm_trap_slice(t23, t24, t17, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t25 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_tha5675rv512q t27 = GM_LD(gm_tha5675rv512q, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tijr008e33o2m *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tijr008e33o2m *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tijr008e33o2m *)gm_out) + 52, 0);
        GM_ST(gm_tha5675rv512q, ((uint8_t *)&(*(gm_tijr008e33o2m *)gm_out)), t27);
        ((uint8_t *)&(*(gm_tijr008e33o2m *)gm_out))[48] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_12ij5jo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_push_12ij5jo F;
    void * gm_l0; /* l */
    gm_tcc1rq4n1avb2 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_uk3cnn9();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1jnet6e((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tcc1rq4n1avb2 t15 = gm_l1;
    GM_ST(gm_tcc1rq4n1avb2, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_12ij5jo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_push_12ij5jo F;
    void * gm_l0; /* l */
    gm_tcc1rq4n1avb2 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_uk3cnn9();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1jnet6e_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tcc1rq4n1avb2 t15 = gm_l1;
    GM_ST(gm_tcc1rq4n1avb2, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1mcf4ec(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tb31k5l794t7p a1) {
    struct gm_fr_push_1mcf4ec F;
    void * gm_l0; /* l */
    gm_tb31k5l794t7p gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_pp58tj3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k2r4f5o((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tb31k5l794t7p t15 = gm_l1;
    GM_ST(gm_tb31k5l794t7p, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1mcf4ec_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tb31k5l794t7p a1) {
    struct gm_fr_push_1mcf4ec F;
    void * gm_l0; /* l */
    gm_tb31k5l794t7p gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_pp58tj3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k2r4f5o_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tb31k5l794t7p t15 = gm_l1;
    GM_ST(gm_tb31k5l794t7p, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9gqhmau(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_9gqhmau F;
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
        gm_b16_8 t9 = gm_f_empty_slice_laia5g6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_gjdu58l((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9gqhmau_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_9gqhmau F;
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
        gm_b16_8 t9 = gm_f_empty_slice_laia5g6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_gjdu58l_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_njfep1h(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_njfep1h F;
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
        gm_b16_8 t9 = gm_f_empty_slice_vndn3a4();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_6u2ahnp((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)a1), 40);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_njfep1h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_njfep1h F;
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
        gm_b16_8 t9 = gm_f_empty_slice_vndn3a4();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_6u2ahnp_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)a1), 40);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_pf02nv6 F;
    void * gm_l0; /* l */
    void * gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_fv6i5s8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5719f1b((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    void * t15 = gm_l1;
    GM_ST(void *, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1jnet6e(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1jnet6e F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1jnet6e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1jnet6e F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5719f1b F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6u2ahnp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_6u2ahnp F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_6u2ahnp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_6u2ahnp F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gjdu58l(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_gjdu58l F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gjdu58l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_gjdu58l F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k2r4f5o(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k2r4f5o F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k2r4f5o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k2r4f5o F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_show_ref_aqt1t7c F;
    void * gm_l0; /* t */
    void * gm_l1; /* e */
    gm_tmm67r2c94d5j gm_l3; /* p */
    GM_STACK_CHECK(&F, 200u);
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
    void * t7 = gm_l1;
    gm_b0_1 t8 = gm_f_effect_ref_6sjtehp((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_show_ref_aqt1t7c F;
    void * gm_l0; /* t */
    void * gm_l1; /* e */
    gm_tmm67r2c94d5j gm_l3; /* p */
    GM_STACK_CHECK(&F, 200u);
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
    void * t7 = gm_l1;
    gm_b0_1 t8 = gm_f_effect_ref_6sjtehp_sso7d0d((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_stack_children_dedraea(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_stack_children_dedraea F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_s1kpkpr((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = gm_l0;
    gm_closure t4 = ((gm_closure){(void *)gm_f_fn_fbum4ej, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_stack_children_dedraea_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_stack_children_dedraea F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_s1kpkpr_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = gm_l0;
    gm_closure t4 = ((gm_closure){(void *)gm_f_fn_fbum4ej, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) void gm_f_truncate_31h1fac(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_31h1fac F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_t7lgvp9 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3t36dlh4g5));
    gm_b16_8 t5 = gm_l2;
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b16_8 t7 = gm_f_format_e79cvtl((void *)NULL, cx, NULL, &t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b0_1 t9 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t2, t3, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_t7lgvp9 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3t36dlh4g5));
    gm_b16_8 t5 = gm_l2;
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b16_8 t7 = gm_f_format_e79cvtl_sso7d0d((void *)NULL, cx, NULL, &t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b0_1 t9 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t2, t3, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bind_fn_pefln9r(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_bind_fn_pefln9r F;
    void * gm_l0; /* bound */
    uint32_t gm_l1; /* local */
    uint32_t gm_l2; /* f */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 198u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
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
                        void * t13 = gm_l0;
                        void * t14 = GM_LD(void *, ((uint8_t *)t13));
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t13) + 8));
                        uint64_t t16 = gm_l5;
                        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_src4tam33qo20j7, 264, 12);
                        uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)t14) + (uintptr_t)t16 * 8));
                        uint32_t t18 = gm_l1;
                        uint8_t t19 = ((t17 == t18));
                        if (t19) {
                            void * t20 = gm_l0;
                            void * t21 = GM_LD(void *, ((uint8_t *)t20));
                            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t20) + 8));
                            uint64_t t23 = gm_l5;
                            if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_src4tam33qo20j7, 265, 13);
                            uint32_t t24 = gm_l2;
                            GM_ST(uint32_t, ((((uint8_t *)t21) + (uintptr_t)t23 * 8) + 4), t24);
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 263, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l4;
            uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t26;
        }
    }
gm_lb1:;
    void * t27 = gm_l0;
    uint32_t t28 = gm_l1;
    uint32_t t29 = gm_l2;
    gm_tcc1rq4n1avb2 t30;
    GM_ST(uint32_t, ((uint8_t *)&t30 + 0), t28);
    GM_ST(uint32_t, ((uint8_t *)&t30 + 4), t29);
    gm_b0_1 t31 = gm_f_push_12ij5jo((void *)NULL, cx, NULL, t27, t30);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_bind_fn_pefln9r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_bind_fn_pefln9r F;
    void * gm_l0; /* bound */
    uint32_t gm_l1; /* local */
    uint32_t gm_l2; /* f */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 198u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = ((uint64_t)0ULL);
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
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
                        void * t13 = gm_l0;
                        void * t14 = GM_LD(void *, ((uint8_t *)t13));
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t13) + 8));
                        uint64_t t16 = gm_l5;
                        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_src4tam33qo20j7, 264, 12);
                        uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)t14) + (uintptr_t)t16 * 8));
                        uint32_t t18 = gm_l1;
                        uint8_t t19 = ((t17 == t18));
                        if (t19) {
                            void * t20 = gm_l0;
                            void * t21 = GM_LD(void *, ((uint8_t *)t20));
                            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t20) + 8));
                            uint64_t t23 = gm_l5;
                            if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_src4tam33qo20j7, 265, 13);
                            uint32_t t24 = gm_l2;
                            GM_ST(uint32_t, ((((uint8_t *)t21) + (uintptr_t)t23 * 8) + 4), t24);
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 263, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l4;
            uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t26;
        }
    }
gm_lb1:;
    void * t27 = gm_l0;
    uint32_t t28 = gm_l1;
    uint32_t t29 = gm_l2;
    gm_tcc1rq4n1avb2 t30;
    GM_ST(uint32_t, ((uint8_t *)&t30 + 0), t28);
    GM_ST(uint32_t, ((uint8_t *)&t30 + 4), t29);
    gm_b0_1 t31 = gm_f_push_12ij5jo_sso7d0d((void *)NULL, cx, NULL, t27, t30);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_bound_of_sn02ojm(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bound_of_sn02ojm F;
    void * gm_l0; /* bound */
    uint32_t gm_l1; /* local */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tcc1rq4n1avb2 gm_l4; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 178u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                {
                    {
                        gm_tcc1rq4n1avb2 t15 = GM_LD(gm_tcc1rq4n1avb2, (((uint8_t *)t12) + (uintptr_t)t14 * 8));
                        gm_l4 = t15;
                        uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
                        uint32_t t17 = gm_l1;
                        uint8_t t18 = ((t16 == t17));
                        if (t18) {
                            uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
                            gm_t9805qtonbsag t20;
                            GM_ST(uint8_t, (uint8_t *)&t20 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t20 + 6, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t20), t19);
                            ((uint8_t *)&t20)[4] = 1;
                            F.ret = t20;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 160, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l3;
            uint64_t t22 = (uint64_t)((uint64_t)t21 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t22;
        }
    }
gm_lb1:;
    gm_t9805qtonbsag t23;
    memset(&t23, 0, sizeof t23);
    F.ret = t23;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_fbum4ej(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_stack_call_poqmlno(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_stack_call_poqmlno F;
    void * gm_l0; /* a */
    uint32_t gm_l1; /* g */
    gm_b16_8 gm_l2; /* args */
    gm_b16_8 gm_l3; /* env */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l5; /* name */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    void * gm_l10; /* body */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    uint32_t gm_l15; /* p */
    uint32_t gm_l16; /* t */
    uint8_t gm_l17; /* memoizable */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_tb31k5l794t7p gm_l20; /* m */
    uint64_t gm_l23; /* c */
    GM_STACK_CHECK(&F, 1535u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tn68el8d14vku gm_l24;
    gm_t9805qtonbsag gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    void * t22 = gm_l0;
    void * t23 = GM_LD(void *, ((uint8_t *)t22));
    void * t24 = GM_LD(void *, (((uint8_t *)t23) + 456));
    uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 456) + 8));
    uint32_t t26 = gm_l1;
    if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_src4tam33qo20j7, 80, 13);
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t24) + (uintptr_t)t26 * 200));
    gm_l5 = t27;
    void * t28 = gm_l0;
    gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t28) + 8));
    gm_l6 = t29;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l7;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t35 = gm_l7;
                {
                    {
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)t33) + (uintptr_t)t35 * 48), 48);
                        uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&F.l8));
                        uint32_t t37 = gm_l1;
                        uint8_t t38 = ((t36 == t37));
                        if (t38) {
                            gm_tl874t2atnlh3 t39 = gm_l4;
                            gm_b16_8 t40 = gm_l5;
                            gm_tnpifv20irnph t41;
                            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t40);
                            gm_b16_8 t42 = gm_f_format_n18n34e((void *)NULL, cx, NULL, t41);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
                            gm_tbgd14esf0jvi t44;
                            GM_ST(uint32_t, (uint8_t *)&t44 + 12, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t44 + 0), t39);
                            GM_ST(gm_b16_8, ((uint8_t *)&t44 + 16), t43);
                            gm_tgeh6n0c7c8kb t45;
                            GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t45 + 8), t44);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t45);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 81, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t46 = gm_l7;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t47;
        }
    }
gm_lb1:;
    void * t48 = gm_l0;
    void * t49 = GM_LD(void *, ((uint8_t *)t48));
    uint32_t t50 = gm_l1;
    gm_tl874t2atnlh3 t51 = gm_l4;
    uint8_t t52 = gm_f_ensure_body_tbtojbv((void *)NULL, cx, NULL, t49, t50, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t53 = (uint8_t)!t52;
    if (t53) {
        gm_tgeh6n0c7c8kb t54;
        memset(&t54, 0, sizeof t54);
        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)0ULL));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
        GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t54);
        goto gm_fdone;
    }
    {
        void * t55 = gm_l0;
        void * t56 = GM_LD(void *, ((uint8_t *)t55));
        uint32_t t57 = gm_l1;
        gm_f_def_of_m512sbu((void *)&F.l9, t56, t57);
    }
    uint8_t t58 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l9) + 40)) != 0);
    if (t58) {
        void * t59 = GM_LD(void *, (((uint8_t *)&F.l9) + 40));
        gm_l10 = t59;
    } else {
        gm_t9qkh0rsooc8d t60 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l9));
        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&t60) + 0));
        uint8_t t62 = (uint8_t)((t61 == ((uint8_t)3ULL)));
        gm_t9qkh0rsooc8d t63;
        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)3ULL));
        if (t62) {
            gm_tl874t2atnlh3 t64 = gm_l4;
            gm_b16_8 t65 = gm_l5;
            gm_tnpifv20irnph t66;
            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 0), t65);
            gm_b16_8 t67 = gm_f_format_koh61mc((void *)NULL, cx, NULL, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
            gm_tbgd14esf0jvi t69;
            GM_ST(uint32_t, (uint8_t *)&t69 + 12, 0);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t69 + 0), t64);
            GM_ST(gm_b16_8, ((uint8_t *)&t69 + 16), t68);
            gm_tgeh6n0c7c8kb t70;
            GM_ST(uint8_t, (uint8_t *)&t70 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t70 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t70 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t70 + 8), t69);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t70);
            goto gm_fdone;
        }
        void * t71 = gm_l0;
        void * t72 = GM_LD(void *, ((uint8_t *)t71));
        gm_tl874t2atnlh3 t73 = gm_l4;
        gm_b16_8 t74;
        GM_ST(void *, (uint8_t *)&t74, (void *)(gm_s9impgj2b5t1c));
        GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(49));
        gm_b0_1 t75 = gm_f_unsupported_t7lgvp9((void *)NULL, cx, NULL, t72, t73, t74);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            gm_tgeh6n0c7c8kb t76;
            memset(&t76, 0, sizeof t76);
            GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)0ULL));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t76);
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t77;
        gm_f_list_vk99g9b((void *)&t77, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t77;
    }
    gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 8));
    gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
    gm_l12 = t79;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t80 = gm_l13;
            uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t82 = (t80 < t81);
            if (!t82) {
                goto gm_lb6;
            }
            {
                uint64_t t83 = gm_l13;
                void * t84 = GM_LD(void *, ((uint8_t *)&gm_l12));
                uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint64_t t86 = gm_l13;
                uint32_t t87 = GM_LD(uint32_t, (((uint8_t *)t84) + (uintptr_t)t86 * 4));
                gm_tn68el8d14vku t88;
                GM_ST(uint32_t, (uint8_t *)&t88 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t88 + 0), t83);
                GM_ST(uint32_t, ((uint8_t *)&t88 + 8), t87);
                gm_l24 = t88;
                {
                    {
                        uint64_t t89 = GM_LD(uint64_t, ((uint8_t *)&gm_l24));
                        gm_l14 = t89;
                        uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)&gm_l24) + 8));
                        gm_l15 = t90;
                        uint64_t t91 = gm_l14;
                        uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint8_t t93 = (t91 < t92);
                        if (t93) {
                            {
                                {
                                    void * t94 = gm_l0;
                                    void * t95 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t97 = gm_l14;
                                    void * t98 = (void *)(((uint8_t *)t95) + (uintptr_t)t97 * 88);
                                    gm_t9805qtonbsag t99 = gm_f_stack_target_7vr78v6(t94, t98);
                                    gm_l25 = t99;
                                    uint8_t t100 = (uint8_t)((((uint8_t *)&gm_l25))[4] != 0);
                                    if (!t100) {
                                        goto gm_lb12;
                                    }
                                    uint32_t t101 = GM_LD(uint32_t, ((uint8_t *)&gm_l25));
                                    gm_l16 = t101;
                                    void * t102 = (void *)((uint8_t *)&F.l11);
                                    uint32_t t103 = gm_l15;
                                    uint32_t t104 = gm_l16;
                                    gm_tcc1rq4n1avb2 t105;
                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 0), t103);
                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 4), t104);
                                    gm_b0_1 t106 = gm_f_push_12ij5jo((void *)NULL, cx, NULL, t102, t105);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb11;
                                }
gm_lb12:;
                            }
gm_lb11:;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 92, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t107 = gm_l13;
            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
            gm_l13 = t108;
        }
    }
gm_lb6:;
    {
        {
            uint8_t t109 = (uint8_t)(((((uint8_t *)&F.l9) + 48))[4] != 0);
            if (t109) {
                goto gm_lb14;
            }
            gm_l28 = ((uint8_t)1);
            goto gm_lb13;
        }
gm_lb14:;
        {
            gm_l28 = ((uint8_t)0);
            goto gm_lb13;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 99, 19);
    }
gm_lb13:;
    uint8_t t110 = gm_l28;
    if (t110) {
        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t112 = ((t111 == ((uint64_t)0ULL)));
        gm_l27 = t112;
    } else {
        gm_l27 = ((uint8_t)0);
    }
    uint8_t t113 = gm_l27;
    if (t113) {
        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
        uint8_t t115 = ((t114 == ((uint64_t)0ULL)));
        gm_l26 = t115;
    } else {
        gm_l26 = ((uint8_t)0);
    }
    uint8_t t116 = gm_l26;
    gm_l17 = t116;
    uint8_t t117 = gm_l17;
    if (t117) {
        void * t118 = gm_l0;
        gm_b16_8 t119 = GM_LD(gm_b16_8, (((uint8_t *)t118) + 88));
        gm_l18 = t119;
        gm_l19 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t120 = gm_l19;
                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint8_t t122 = (t120 < t121);
                if (!t122) {
                    goto gm_lb16;
                }
                {
                    void * t123 = GM_LD(void *, ((uint8_t *)&gm_l18));
                    uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint64_t t125 = gm_l19;
                    {
                        {
                            gm_tb31k5l794t7p t126 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t123) + (uintptr_t)t125 * 16));
                            gm_l20 = t126;
                            uint32_t t127 = GM_LD(uint32_t, ((uint8_t *)&gm_l20));
                            uint32_t t128 = gm_l1;
                            uint8_t t129 = ((t127 == t128));
                            if (t129) {
                                uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                memset(&(*(gm_toabfckqu3onu *)gm_out), 0, sizeof (*(gm_toabfckqu3onu *)gm_out));
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 0;
                                GM_ST(uint64_t, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t130);
                                goto gm_fdone;
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 101, 9);
                    }
gm_lb19:;
                }
gm_lb18:;
                uint64_t t131 = gm_l19;
                uint64_t t132 = (uint64_t)((uint64_t)t131 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t132;
            }
        }
gm_lb16:;
    }
    {
        void * t133 = gm_l0;
        memmove(((uint8_t *)&F.l21), (((uint8_t *)t133) + 48), 40);
    }
    {
        void * t134 = gm_l0;
        gm_trqfvmjtt4sij t135;
        gm_f_list_o00nc4s((void *)&t135, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t134) + 48), t135);
    }
    void * t136 = gm_l0;
    void * t137 = (void *)(((uint8_t *)t136) + 48);
    gm_b16_8 t138 = gm_l3;
    gm_b0_1 t139 = gm_f_extend_2kurgou((void *)NULL, cx, NULL, t137, t138);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t140 = gm_l0;
        uint32_t t141 = gm_l1;
        void * t142 = gm_l10;
        gm_trqfvmjtt4sij t143 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l11));
        gm_f_stack_push_expr_bdl56rb((void *)&F.l22, (void *)NULL, cx, NULL, t140, t141, &t143, t142);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t144 = gm_l0;
        memmove((((uint8_t *)t144) + 48), ((uint8_t *)&F.l21), 40);
    }
    uint8_t t145 = (uint8_t)!((((uint8_t *)&F.l22))[0] != 0);
    if (t145) {
    } else {
        gm_tgeh6n0c7c8kb t146 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&F.l22) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
        GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t146);
        goto gm_fdone;
    }
    uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
    void * t148 = gm_l0;
    uint32_t t149 = gm_l1;
    uint64_t t150 = gm_f_stack_frame_68512ca((void *)NULL, cx, NULL, t148, t149);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t r151; bool o152 = __builtin_add_overflow(t147, t150, &r151);
    uint64_t t153 = o152 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r151;
    gm_l23 = t153;
    uint8_t t154 = gm_l17;
    if (t154) {
        void * t155 = gm_l0;
        void * t156 = (void *)(((uint8_t *)t155) + 88);
        uint32_t t157 = gm_l1;
        uint64_t t158 = gm_l23;
        gm_tb31k5l794t7p t159;
        GM_ST(uint32_t, (uint8_t *)&t159 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t159 + 0), t157);
        GM_ST(uint64_t, ((uint8_t *)&t159 + 8), t158);
        gm_b0_1 t160 = gm_f_push_1mcf4ec((void *)NULL, cx, NULL, t156, t159);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint64_t t161 = gm_l23;
        memset(&(*(gm_toabfckqu3onu *)gm_out), 0, sizeof (*(gm_toabfckqu3onu *)gm_out));
        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 0;
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t161);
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
__attribute__((aligned(4))) void gm_f_stack_call_poqmlno_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_stack_call_poqmlno F;
    void * gm_l0; /* a */
    uint32_t gm_l1; /* g */
    gm_b16_8 gm_l2; /* args */
    gm_b16_8 gm_l3; /* env */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l5; /* name */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    void * gm_l10; /* body */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    uint32_t gm_l15; /* p */
    uint32_t gm_l16; /* t */
    uint8_t gm_l17; /* memoizable */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_tb31k5l794t7p gm_l20; /* m */
    uint64_t gm_l23; /* c */
    GM_STACK_CHECK(&F, 1535u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tn68el8d14vku gm_l24;
    gm_t9805qtonbsag gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    void * t22 = gm_l0;
    void * t23 = GM_LD(void *, ((uint8_t *)t22));
    void * t24 = GM_LD(void *, (((uint8_t *)t23) + 456));
    uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 456) + 8));
    uint32_t t26 = gm_l1;
    if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_src4tam33qo20j7, 80, 13);
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t24) + (uintptr_t)t26 * 200));
    gm_l5 = t27;
    void * t28 = gm_l0;
    gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t28) + 8));
    gm_l6 = t29;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l7;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t35 = gm_l7;
                {
                    {
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)t33) + (uintptr_t)t35 * 48), 48);
                        uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&F.l8));
                        uint32_t t37 = gm_l1;
                        uint8_t t38 = ((t36 == t37));
                        if (t38) {
                            gm_tl874t2atnlh3 t39 = gm_l4;
                            gm_b16_8 t40 = gm_l5;
                            gm_tnpifv20irnph t41;
                            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t40);
                            gm_b16_8 t42 = gm_f_format_n18n34e_sso7d0d((void *)NULL, cx, NULL, t41);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
                            gm_tbgd14esf0jvi t44;
                            GM_ST(uint32_t, (uint8_t *)&t44 + 12, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t44 + 0), t39);
                            GM_ST(gm_b16_8, ((uint8_t *)&t44 + 16), t43);
                            gm_tgeh6n0c7c8kb t45;
                            GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t45 + 8), t44);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t45);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 81, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t46 = gm_l7;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t47;
        }
    }
gm_lb1:;
    void * t48 = gm_l0;
    void * t49 = GM_LD(void *, ((uint8_t *)t48));
    uint32_t t50 = gm_l1;
    gm_tl874t2atnlh3 t51 = gm_l4;
    uint8_t t52 = gm_f_ensure_body_tbtojbv_sso7d0d((void *)NULL, cx, NULL, t49, t50, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t53 = (uint8_t)!t52;
    if (t53) {
        gm_tgeh6n0c7c8kb t54;
        memset(&t54, 0, sizeof t54);
        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)0ULL));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
        GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t54);
        goto gm_fdone;
    }
    {
        void * t55 = gm_l0;
        void * t56 = GM_LD(void *, ((uint8_t *)t55));
        uint32_t t57 = gm_l1;
        gm_f_def_of_m512sbu((void *)&F.l9, t56, t57);
    }
    uint8_t t58 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l9) + 40)) != 0);
    if (t58) {
        void * t59 = GM_LD(void *, (((uint8_t *)&F.l9) + 40));
        gm_l10 = t59;
    } else {
        gm_t9qkh0rsooc8d t60 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l9));
        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&t60) + 0));
        uint8_t t62 = (uint8_t)((t61 == ((uint8_t)3ULL)));
        gm_t9qkh0rsooc8d t63;
        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)3ULL));
        if (t62) {
            gm_tl874t2atnlh3 t64 = gm_l4;
            gm_b16_8 t65 = gm_l5;
            gm_tnpifv20irnph t66;
            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 0), t65);
            gm_b16_8 t67 = gm_f_format_koh61mc_sso7d0d((void *)NULL, cx, NULL, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
            gm_tbgd14esf0jvi t69;
            GM_ST(uint32_t, (uint8_t *)&t69 + 12, 0);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t69 + 0), t64);
            GM_ST(gm_b16_8, ((uint8_t *)&t69 + 16), t68);
            gm_tgeh6n0c7c8kb t70;
            GM_ST(uint8_t, (uint8_t *)&t70 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t70 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t70 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t70 + 8), t69);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t70);
            goto gm_fdone;
        }
        void * t71 = gm_l0;
        void * t72 = GM_LD(void *, ((uint8_t *)t71));
        gm_tl874t2atnlh3 t73 = gm_l4;
        gm_b16_8 t74;
        GM_ST(void *, (uint8_t *)&t74, (void *)(gm_s9impgj2b5t1c));
        GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(49));
        gm_b0_1 t75 = gm_f_unsupported_t7lgvp9_sso7d0d((void *)NULL, cx, NULL, t72, t73, t74);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            gm_tgeh6n0c7c8kb t76;
            memset(&t76, 0, sizeof t76);
            GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)0ULL));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t76);
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t77;
        gm_f_list_vk99g9b_sso7d0d((void *)&t77, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t77;
    }
    gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 8));
    gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
    gm_l12 = t79;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t80 = gm_l13;
            uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t82 = (t80 < t81);
            if (!t82) {
                goto gm_lb6;
            }
            {
                uint64_t t83 = gm_l13;
                void * t84 = GM_LD(void *, ((uint8_t *)&gm_l12));
                uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint64_t t86 = gm_l13;
                uint32_t t87 = GM_LD(uint32_t, (((uint8_t *)t84) + (uintptr_t)t86 * 4));
                gm_tn68el8d14vku t88;
                GM_ST(uint32_t, (uint8_t *)&t88 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t88 + 0), t83);
                GM_ST(uint32_t, ((uint8_t *)&t88 + 8), t87);
                gm_l24 = t88;
                {
                    {
                        uint64_t t89 = GM_LD(uint64_t, ((uint8_t *)&gm_l24));
                        gm_l14 = t89;
                        uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)&gm_l24) + 8));
                        gm_l15 = t90;
                        uint64_t t91 = gm_l14;
                        uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint8_t t93 = (t91 < t92);
                        if (t93) {
                            {
                                {
                                    void * t94 = gm_l0;
                                    void * t95 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t97 = gm_l14;
                                    void * t98 = (void *)(((uint8_t *)t95) + (uintptr_t)t97 * 88);
                                    gm_t9805qtonbsag t99 = gm_f_stack_target_7vr78v6(t94, t98);
                                    gm_l25 = t99;
                                    uint8_t t100 = (uint8_t)((((uint8_t *)&gm_l25))[4] != 0);
                                    if (!t100) {
                                        goto gm_lb12;
                                    }
                                    uint32_t t101 = GM_LD(uint32_t, ((uint8_t *)&gm_l25));
                                    gm_l16 = t101;
                                    void * t102 = (void *)((uint8_t *)&F.l11);
                                    uint32_t t103 = gm_l15;
                                    uint32_t t104 = gm_l16;
                                    gm_tcc1rq4n1avb2 t105;
                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 0), t103);
                                    GM_ST(uint32_t, ((uint8_t *)&t105 + 4), t104);
                                    gm_b0_1 t106 = gm_f_push_12ij5jo_sso7d0d((void *)NULL, cx, NULL, t102, t105);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb11;
                                }
gm_lb12:;
                            }
gm_lb11:;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 92, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t107 = gm_l13;
            uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
            gm_l13 = t108;
        }
    }
gm_lb6:;
    {
        {
            uint8_t t109 = (uint8_t)(((((uint8_t *)&F.l9) + 48))[4] != 0);
            if (t109) {
                goto gm_lb14;
            }
            gm_l28 = ((uint8_t)1);
            goto gm_lb13;
        }
gm_lb14:;
        {
            gm_l28 = ((uint8_t)0);
            goto gm_lb13;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 99, 19);
    }
gm_lb13:;
    uint8_t t110 = gm_l28;
    if (t110) {
        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t112 = ((t111 == ((uint64_t)0ULL)));
        gm_l27 = t112;
    } else {
        gm_l27 = ((uint8_t)0);
    }
    uint8_t t113 = gm_l27;
    if (t113) {
        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
        uint8_t t115 = ((t114 == ((uint64_t)0ULL)));
        gm_l26 = t115;
    } else {
        gm_l26 = ((uint8_t)0);
    }
    uint8_t t116 = gm_l26;
    gm_l17 = t116;
    uint8_t t117 = gm_l17;
    if (t117) {
        void * t118 = gm_l0;
        gm_b16_8 t119 = GM_LD(gm_b16_8, (((uint8_t *)t118) + 88));
        gm_l18 = t119;
        gm_l19 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t120 = gm_l19;
                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                uint8_t t122 = (t120 < t121);
                if (!t122) {
                    goto gm_lb16;
                }
                {
                    void * t123 = GM_LD(void *, ((uint8_t *)&gm_l18));
                    uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint64_t t125 = gm_l19;
                    {
                        {
                            gm_tb31k5l794t7p t126 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t123) + (uintptr_t)t125 * 16));
                            gm_l20 = t126;
                            uint32_t t127 = GM_LD(uint32_t, ((uint8_t *)&gm_l20));
                            uint32_t t128 = gm_l1;
                            uint8_t t129 = ((t127 == t128));
                            if (t129) {
                                uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                memset(&(*(gm_toabfckqu3onu *)gm_out), 0, sizeof (*(gm_toabfckqu3onu *)gm_out));
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 0;
                                GM_ST(uint64_t, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t130);
                                goto gm_fdone;
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 101, 9);
                    }
gm_lb19:;
                }
gm_lb18:;
                uint64_t t131 = gm_l19;
                uint64_t t132 = (uint64_t)((uint64_t)t131 + (uint64_t)((uint64_t)1ULL));
                gm_l19 = t132;
            }
        }
gm_lb16:;
    }
    {
        void * t133 = gm_l0;
        memmove(((uint8_t *)&F.l21), (((uint8_t *)t133) + 48), 40);
    }
    {
        void * t134 = gm_l0;
        gm_trqfvmjtt4sij t135;
        gm_f_list_o00nc4s_sso7d0d((void *)&t135, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t134) + 48), t135);
    }
    void * t136 = gm_l0;
    void * t137 = (void *)(((uint8_t *)t136) + 48);
    gm_b16_8 t138 = gm_l3;
    gm_b0_1 t139 = gm_f_extend_2kurgou_sso7d0d((void *)NULL, cx, NULL, t137, t138);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t140 = gm_l0;
        uint32_t t141 = gm_l1;
        void * t142 = gm_l10;
        gm_trqfvmjtt4sij t143 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l11));
        gm_f_stack_push_expr_bdl56rb_sso7d0d((void *)&F.l22, (void *)NULL, cx, NULL, t140, t141, &t143, t142);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t144 = gm_l0;
        memmove((((uint8_t *)t144) + 48), ((uint8_t *)&F.l21), 40);
    }
    uint8_t t145 = (uint8_t)!((((uint8_t *)&F.l22))[0] != 0);
    if (t145) {
    } else {
        gm_tgeh6n0c7c8kb t146 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&F.l22) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
        GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t146);
        goto gm_fdone;
    }
    uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
    void * t148 = gm_l0;
    uint32_t t149 = gm_l1;
    uint64_t t150 = gm_f_stack_frame_68512ca_sso7d0d((void *)NULL, cx, NULL, t148, t149);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t r151; bool o152 = __builtin_add_overflow(t147, t150, &r151);
    uint64_t t153 = o152 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r151;
    gm_l23 = t153;
    uint8_t t154 = gm_l17;
    if (t154) {
        void * t155 = gm_l0;
        void * t156 = (void *)(((uint8_t *)t155) + 88);
        uint32_t t157 = gm_l1;
        uint64_t t158 = gm_l23;
        gm_tb31k5l794t7p t159;
        GM_ST(uint32_t, (uint8_t *)&t159 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t159 + 0), t157);
        GM_ST(uint64_t, ((uint8_t *)&t159 + 8), t158);
        gm_b0_1 t160 = gm_f_push_1mcf4ec_sso7d0d((void *)NULL, cx, NULL, t156, t159);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint64_t t161 = gm_l23;
        memset(&(*(gm_toabfckqu3onu *)gm_out), 0, sizeof (*(gm_toabfckqu3onu *)gm_out));
        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 0;
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t161);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_stack_children_dedraea(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_stack_children_dedraea_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_stack_expr_33aekgt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_stack_expr_33aekgt F;
    void * gm_l0; /* a */
    void * gm_l1; /* e */
    uint64_t gm_l2; /* m */
    gm_b16_8 gm_l4; /* args */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    uint64_t gm_l8; /* c */
    uint32_t gm_l9; /* g */
    void * gm_l10; /* f */
    uint32_t gm_l11; /* g */
    gm_tiilmfd16v3fc gm_l12; /* eref */
    uint32_t gm_l13; /* op */
    void * gm_l14; /* w */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* i */
    uint64_t gm_l18; /* c */
    void * gm_l19; /* f */
    uint32_t gm_l20; /* g */
    gm_tiilmfd16v3fc gm_l21; /* eref */
    uint32_t gm_l22; /* op */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    gm_t4lnf71mruqpt gm_l27; /* h */
    void * gm_l28; /* x */
    uint32_t gm_l29; /* id */
    gm_b16_8 gm_l31; /* decls */
    void * gm_l32; /* value */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint32_t gm_l35; /* d */
    void * gm_l37; /* stack */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    gm_b16_8 gm_l41; /* ops */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint64_t gm_l44; /* op */
    uint32_t gm_l45; /* c */
    uint64_t gm_l46; /* depth */
    void * gm_l48; /* b */
    gm_b16_8 gm_l51; /* <tmp> */
    uint64_t gm_l52; /* <tmp> */
    gm_trcmmd12cefb1 gm_l53; /* st */
    uint32_t gm_l54; /* local */
    void * gm_l55; /* init */
    uint32_t gm_l56; /* t */
    gm_b16_8 gm_l57; /* <tmp> */
    uint64_t gm_l58; /* <tmp> */
    void * gm_l59; /* c */
    gm_b16_8 gm_l60; /* <tmp> */
    uint64_t gm_l61; /* <tmp> */
    void * gm_l62; /* c */
    GM_STACK_CHECK(&F, 5306u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_toabfckqu3onu gm_l63;
    gm_toabfckqu3onu gm_l64;
    gm_toabfckqu3onu gm_l65;
    gm_t9805qtonbsag gm_l66;
    gm_toabfckqu3onu gm_l67;
    gm_toabfckqu3onu gm_l68;
    gm_toabfckqu3onu gm_l69;
    gm_toabfckqu3onu gm_l70;
    gm_t9805qtonbsag gm_l71;
    gm_toabfckqu3onu gm_l72;
    gm_toabfckqu3onu gm_l73;
    gm_toabfckqu3onu gm_l74;
    gm_tlehlk3mrhb8h gm_l75;
    gm_toabfckqu3onu gm_l76;
    gm_toabfckqu3onu gm_l77;
    gm_tn68el8d14vku gm_l78;
    gm_toabfckqu3onu gm_l79;
    gm_tijr008e33o2m gm_l80;
    gm_tijr008e33o2m gm_l81;
    gm_t9805qtonbsag gm_l82;
    gm_toabfckqu3onu gm_l83;
    gm_toabfckqu3onu gm_l84;
    {
        void * t73 = gm_l0;
        void * t74 = GM_LD(void *, ((uint8_t *)t73));
        void * t75 = (void *)(((uint8_t *)t74) + 8);
        void * t76 = gm_l1;
        gm_t88rcucg1b7uk t77 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t76));
        uint8_t t78 = gm_f_mentions_error_37knu7r(t75, GM_CONV(gm_csguankko4lmhd, t77));
        if (t78) {
            gm_tgeh6n0c7c8kb t79;
            memset(&t79, 0, sizeof t79);
            GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)0ULL));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t79);
            goto gm_fdone;
        }
        gm_l2 = ((uint64_t)0ULL);
        void * t80 = gm_l1;
        {
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, ((((uint8_t *)t80) + 8) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)35ULL));
                    if (!t82) {
                        goto gm_lb2;
                    }
                    memmove(((uint8_t *)&F.l3), ((((uint8_t *)t80) + 8) + 8), 40);
                    gm_b16_8 t83 = GM_LD(gm_b16_8, (((((uint8_t *)t80) + 8) + 8) + 40));
                    gm_l4 = t83;
                    gm_l6 = ((uint64_t)0ULL);
                    uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    gm_l5 = t84;
                    {
                        for (;;) {
                            uint64_t t85 = gm_l6;
                            uint64_t t86 = gm_l5;
                            uint8_t t87 = (t85 < t86);
                            if (!t87) {
                                goto gm_lb3;
                            }
                            {
                                {
                                    {
                                        uint64_t t88 = gm_l6;
                                        gm_l7 = t88;
                                        uint64_t t89 = gm_l2;
                                        void * t90 = gm_l0;
                                        void * t91 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t93 = gm_l7;
                                        void * t94 = (void *)(((uint8_t *)t91) + (uintptr_t)t93 * 88);
                                        gm_f_stack_expr_33aekgt((void *)&gm_l63, (void *)NULL, cx, NULL, t90, t94);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t95 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                                        if (t95) {
                                        } else {
                                            gm_tgeh6n0c7c8kb t96 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l63) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t96);
                                            goto gm_fdone;
                                        }
                                        uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l63) + 8));
                                        uint64_t t98 = (t89 > t97 ? t89 : t97);
                                        gm_l2 = t98;
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 172, 13);
                                }
gm_lb6:;
                            }
gm_lb5:;
                            uint64_t t99 = gm_l6;
                            uint64_t t100 = (uint64_t)((uint64_t)t99 + (uint64_t)((uint64_t)1ULL));
                            gm_l6 = t100;
                        }
                    }
gm_lb3:;
                    gm_l8 = ((uint64_t)0ULL);
                    {
                        {
                            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)0ULL));
                            if (!t102) {
                                goto gm_lb9;
                            }
                            uint32_t t103 = GM_LD(uint32_t, (((uint8_t *)&F.l3) + 8));
                            gm_l9 = t103;
                            void * t104 = gm_l0;
                            uint32_t t105 = gm_l9;
                            gm_b16_8 t106 = gm_l4;
                            gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                            void * t108 = gm_l0;
                            gm_b16_8 t109 = GM_LD(gm_b16_8, (((uint8_t *)t108) + 48));
                            gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                            void * t111 = gm_l1;
                            gm_tl874t2atnlh3 t112 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t111) + 72));
                            gm_f_stack_call_poqmlno((void *)&gm_l64, (void *)NULL, cx, NULL, t104, t105, t107, t110, t112);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t113 = (uint8_t)!((((uint8_t *)&gm_l64))[0] != 0);
                            if (t113) {
                            } else {
                                gm_tgeh6n0c7c8kb t114 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l64) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t114);
                                goto gm_fdone;
                            }
                            uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l64) + 8));
                            gm_l8 = t115;
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t117 = (uint8_t)(t116 == ((uint8_t)2ULL));
                            if (!t117) {
                                goto gm_lb10;
                            }
                            void * t118 = GM_LD(void *, (((uint8_t *)&F.l3) + 8));
                            gm_l10 = t118;
                            {
                                uint64_t t119 = gm_l2;
                                void * t120 = gm_l0;
                                void * t121 = gm_l10;
                                gm_f_stack_expr_33aekgt((void *)&gm_l65, (void *)NULL, cx, NULL, t120, t121);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t122 = (uint8_t)!((((uint8_t *)&gm_l65))[0] != 0);
                                if (t122) {
                                } else {
                                    gm_tgeh6n0c7c8kb t123 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l65) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                    GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t123);
                                    goto gm_fdone;
                                }
                                uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l65) + 8));
                                uint64_t t125 = (t119 > t124 ? t119 : t124);
                                gm_l2 = t125;
                            }
                            void * t126 = gm_l0;
                            void * t127 = gm_l10;
                            gm_t9805qtonbsag t128 = gm_f_stack_target_7vr78v6(t126, t127);
                            gm_l66 = t128;
                            uint8_t t129 = (uint8_t)((((uint8_t *)&gm_l66))[4] != 0);
                            if (t129) {
                                uint32_t t130 = GM_LD(uint32_t, ((uint8_t *)&gm_l66));
                                gm_l11 = t130;
                            } else {
                                void * t131 = gm_l1;
                                gm_tl874t2atnlh3 t132 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t131) + 72));
                                gm_b16_8 t133;
                                GM_ST(void *, (uint8_t *)&t133, (void *)(gm_sg0997vvtiund));
                                GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(64));
                                gm_tbgd14esf0jvi t134;
                                GM_ST(uint32_t, (uint8_t *)&t134 + 12, 0);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t134 + 0), t132);
                                GM_ST(gm_b16_8, ((uint8_t *)&t134 + 16), t133);
                                gm_tgeh6n0c7c8kb t135;
                                GM_ST(uint8_t, (uint8_t *)&t135 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t135 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t135 + 8), t134);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t135);
                                goto gm_fdone;
                            }
                            {
                                void * t136 = gm_l0;
                                uint32_t t137 = gm_l11;
                                gm_b16_8 t138 = gm_l4;
                                gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&t138));
                                void * t140 = gm_l0;
                                gm_b16_8 t141 = GM_LD(gm_b16_8, (((uint8_t *)t140) + 48));
                                gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&t141));
                                void * t143 = gm_l1;
                                gm_tl874t2atnlh3 t144 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t143) + 72));
                                gm_f_stack_call_poqmlno((void *)&gm_l67, (void *)NULL, cx, NULL, t136, t137, t139, t142, t144);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t145 = (uint8_t)!((((uint8_t *)&gm_l67))[0] != 0);
                            if (t145) {
                            } else {
                                gm_tgeh6n0c7c8kb t146 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l67) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t146);
                                goto gm_fdone;
                            }
                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l67) + 8));
                            gm_l8 = t147;
                            goto gm_lb8;
                        }
gm_lb10:;
                        {
                            uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t149 = (uint8_t)(t148 == ((uint8_t)1ULL));
                            if (!t149) {
                                goto gm_lb11;
                            }
                            {
                                memmove(((uint8_t *)&gm_l12), (((uint8_t *)&F.l3) + 8), 24);
                            }
                            uint32_t t150 = GM_LD(uint32_t, ((((uint8_t *)&F.l3) + 8) + 24));
                            gm_l13 = t150;
                            {
                                void * t151 = gm_l0;
                                void * t152 = (void *)((uint8_t *)&gm_l12);
                                uint32_t t153 = gm_l13;
                                gm_b16_8 t154 = gm_l4;
                                gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&t154));
                                void * t156 = gm_l1;
                                gm_tl874t2atnlh3 t157 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t156) + 72));
                                gm_f_stack_perform_soivemm((void *)&gm_l68, (void *)NULL, cx, NULL, t151, t152, t153, t155, t157);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t158 = (uint8_t)!((((uint8_t *)&gm_l68))[0] != 0);
                            if (t158) {
                            } else {
                                gm_tgeh6n0c7c8kb t159 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l68) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t159);
                                goto gm_fdone;
                            }
                            uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&gm_l68) + 8));
                            gm_l8 = t160;
                            goto gm_lb8;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 174, 13);
                    }
gm_lb8:;
                    uint64_t t161 = gm_l2;
                    uint64_t t162 = gm_l8;
                    uint64_t t163 = (t161 > t162 ? t161 : t162);
                    gm_l2 = t163;
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t164 = GM_LD(uint8_t, ((((uint8_t *)t80) + 8) + 0));
                    uint8_t t165 = (uint8_t)(t164 == ((uint8_t)56ULL));
                    if (!t165) {
                        goto gm_lb12;
                    }
                    void * t166 = GM_LD(void *, ((((uint8_t *)t80) + 8) + 8));
                    gm_l14 = t166;
                    gm_l16 = ((uint64_t)0ULL);
                    void * t167 = gm_l14;
                    uint64_t t168 = GM_LD(uint64_t, ((((uint8_t *)t167) + 72) + 8));
                    gm_l15 = t168;
                    {
                        for (;;) {
                            uint64_t t169 = gm_l16;
                            uint64_t t170 = gm_l15;
                            uint8_t t171 = (t169 < t170);
                            if (!t171) {
                                goto gm_lb13;
                            }
                            {
                                {
                                    {
                                        uint64_t t172 = gm_l16;
                                        gm_l17 = t172;
                                        uint64_t t173 = gm_l2;
                                        void * t174 = gm_l0;
                                        void * t175 = gm_l14;
                                        void * t176 = GM_LD(void *, (((uint8_t *)t175) + 72));
                                        uint64_t t177 = GM_LD(uint64_t, ((((uint8_t *)t175) + 72) + 8));
                                        uint64_t t178 = gm_l17;
                                        if ((uintptr_t)t178 >= (uintptr_t)(t177)) gm_trap_index((uintptr_t)t178, t177, gm_src4tam33qo20j7, 188, 67);
                                        void * t179 = (void *)(((uint8_t *)t176) + (uintptr_t)t178 * 88);
                                        gm_f_stack_expr_33aekgt((void *)&gm_l69, (void *)NULL, cx, NULL, t174, t179);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t180 = (uint8_t)!((((uint8_t *)&gm_l69))[0] != 0);
                                        if (t180) {
                                        } else {
                                            gm_tgeh6n0c7c8kb t181 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l69) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t181);
                                            goto gm_fdone;
                                        }
                                        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l69) + 8));
                                        uint64_t t183 = (t173 > t182 ? t173 : t182);
                                        gm_l2 = t183;
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 188, 13);
                                }
gm_lb16:;
                            }
gm_lb15:;
                            uint64_t t184 = gm_l16;
                            uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                            gm_l16 = t185;
                        }
                    }
gm_lb13:;
                    gm_l18 = ((uint64_t)0ULL);
                    void * t186 = gm_l14;
                    {
                        {
                            uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)t186) + 0));
                            uint8_t t188 = (uint8_t)(t187 == ((uint8_t)1ULL));
                            if (!t188) {
                                goto gm_lb19;
                            }
                            void * t189 = GM_LD(void *, (((uint8_t *)t186) + 8));
                            gm_l19 = t189;
                            {
                                uint64_t t190 = gm_l2;
                                void * t191 = gm_l0;
                                void * t192 = gm_l19;
                                gm_f_stack_expr_33aekgt((void *)&gm_l70, (void *)NULL, cx, NULL, t191, t192);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t193 = (uint8_t)!((((uint8_t *)&gm_l70))[0] != 0);
                                if (t193) {
                                } else {
                                    gm_tgeh6n0c7c8kb t194 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l70) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                    GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t194);
                                    goto gm_fdone;
                                }
                                uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&gm_l70) + 8));
                                uint64_t t196 = (t190 > t195 ? t190 : t195);
                                gm_l2 = t196;
                            }
                            void * t197 = gm_l0;
                            void * t198 = gm_l19;
                            gm_t9805qtonbsag t199 = gm_f_stack_target_7vr78v6(t197, t198);
                            gm_l71 = t199;
                            uint8_t t200 = (uint8_t)((((uint8_t *)&gm_l71))[4] != 0);
                            if (t200) {
                                uint32_t t201 = GM_LD(uint32_t, ((uint8_t *)&gm_l71));
                                gm_l20 = t201;
                            } else {
                                void * t202 = gm_l1;
                                gm_tl874t2atnlh3 t203 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t202) + 72));
                                gm_b16_8 t204;
                                GM_ST(void *, (uint8_t *)&t204, (void *)(gm_s2sodn6uclrlt));
                                GM_ST(uintptr_t, (uint8_t *)&t204 + 8, (uintptr_t)(62));
                                gm_tbgd14esf0jvi t205;
                                GM_ST(uint32_t, (uint8_t *)&t205 + 12, 0);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t205 + 0), t203);
                                GM_ST(gm_b16_8, ((uint8_t *)&t205 + 16), t204);
                                gm_tgeh6n0c7c8kb t206;
                                GM_ST(uint8_t, (uint8_t *)&t206 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t206 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t206 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t206 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t206 + 8), t205);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t206);
                                goto gm_fdone;
                            }
                            {
                                void * t207 = gm_l0;
                                uint32_t t208 = gm_l20;
                                gm_b16_8 t209 = gm_f_empty_slice_g3tddrb_2();
                                gm_b16_8 t210 = GM_LD(gm_b16_8, ((uint8_t *)&t209));
                                void * t211 = gm_l0;
                                gm_b16_8 t212 = GM_LD(gm_b16_8, (((uint8_t *)t211) + 48));
                                gm_b16_8 t213 = GM_LD(gm_b16_8, ((uint8_t *)&t212));
                                void * t214 = gm_l1;
                                gm_tl874t2atnlh3 t215 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t214) + 72));
                                gm_f_stack_call_poqmlno((void *)&gm_l72, (void *)NULL, cx, NULL, t207, t208, t210, t213, t215);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t216 = (uint8_t)!((((uint8_t *)&gm_l72))[0] != 0);
                            if (t216) {
                            } else {
                                gm_tgeh6n0c7c8kb t217 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l72) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t217);
                                goto gm_fdone;
                            }
                            uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)&gm_l72) + 8));
                            gm_l18 = t218;
                            goto gm_lb18;
                        }
gm_lb19:;
                        {
                            uint8_t t219 = GM_LD(uint8_t, (((uint8_t *)t186) + 0));
                            uint8_t t220 = (uint8_t)(t219 == ((uint8_t)0ULL));
                            if (!t220) {
                                goto gm_lb20;
                            }
                            {
                                memmove(((uint8_t *)&gm_l21), (((uint8_t *)t186) + 8), 24);
                            }
                            uint32_t t221 = GM_LD(uint32_t, ((((uint8_t *)t186) + 8) + 24));
                            gm_l22 = t221;
                            {
                                void * t222 = gm_l0;
                                void * t223 = (void *)((uint8_t *)&gm_l21);
                                uint32_t t224 = gm_l22;
                                gm_b16_8 t225 = gm_f_empty_slice_g3tddrb_2();
                                gm_b16_8 t226 = GM_LD(gm_b16_8, ((uint8_t *)&t225));
                                void * t227 = gm_l1;
                                gm_tl874t2atnlh3 t228 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t227) + 72));
                                gm_f_stack_perform_soivemm((void *)&gm_l73, (void *)NULL, cx, NULL, t222, t223, t224, t226, t228);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t229 = (uint8_t)!((((uint8_t *)&gm_l73))[0] != 0);
                            if (t229) {
                            } else {
                                gm_tgeh6n0c7c8kb t230 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l73) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t230);
                                goto gm_fdone;
                            }
                            uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l73) + 8));
                            gm_l18 = t231;
                            goto gm_lb18;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 190, 13);
                    }
gm_lb18:;
                    uint64_t t232 = gm_l2;
                    uint64_t t233 = gm_l18;
                    uint64_t t234 = (t232 > t233 ? t232 : t233);
                    gm_l2 = t234;
                    goto gm_lb1;
                }
gm_lb12:;
            }
            {
                {
                    {
                        uint8_t t235 = GM_LD(uint8_t, ((((uint8_t *)t80) + 8) + 0));
                        uint8_t t236 = (uint8_t)(t235 == ((uint8_t)60ULL));
                        if (!t236) {
                            goto gm_lb21;
                        }
                        memmove(((uint8_t *)&F.l23), ((((uint8_t *)t80) + 8) + 8), 40);
                        gm_trqfvmjtt4sij t237;
                        gm_f_list_o00nc4s((void *)&t237, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l24 = t237;
                        gm_b16_8 t238 = GM_LD(gm_b16_8, (((uint8_t *)&F.l23) + 8));
                        gm_l25 = t238;
                        gm_l26 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t239 = gm_l26;
                                uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                uint8_t t241 = (t239 < t240);
                                if (!t241) {
                                    goto gm_lb22;
                                }
                                {
                                    void * t242 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                    uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                    uint64_t t244 = gm_l26;
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l27), (((uint8_t *)t242) + (uintptr_t)t244 * 32), 32);
                                            {
                                                {
                                                    uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                                                    uint8_t t246 = (uint8_t)(t245 == ((uint8_t)0ULL));
                                                    if (!t246) {
                                                        goto gm_lb28;
                                                    }
                                                    void * t247 = GM_LD(void *, (((uint8_t *)&gm_l27) + 8));
                                                    gm_l28 = t247;
                                                    uint64_t t248 = gm_l2;
                                                    void * t249 = gm_l0;
                                                    void * t250 = gm_l28;
                                                    gm_f_stack_expr_33aekgt((void *)&gm_l74, (void *)NULL, cx, NULL, t249, t250);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint8_t t251 = (uint8_t)!((((uint8_t *)&gm_l74))[0] != 0);
                                                    if (t251) {
                                                    } else {
                                                        gm_tgeh6n0c7c8kb t252 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l74) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                                        GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t252);
                                                        goto gm_fdone;
                                                    }
                                                    uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&gm_l74) + 8));
                                                    uint64_t t254 = (t248 > t253 ? t248 : t253);
                                                    gm_l2 = t254;
                                                    {
                                                        {
                                                            {
                                                                void * t255 = gm_l0;
                                                                void * t256 = GM_LD(void *, ((uint8_t *)t255));
                                                                void * t257 = (void *)(((uint8_t *)t256) + 8);
                                                                void * t258 = gm_l28;
                                                                gm_t88rcucg1b7uk t259 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t258));
                                                                gm_f_kind_jcnt4hm((void *)&gm_l75, t257, GM_CONV(gm_csguankko4lmhd, t259));
                                                            }
                                                            uint8_t t260 = GM_LD(uint8_t, (((uint8_t *)&gm_l75) + 0));
                                                            uint8_t t261 = (uint8_t)(t260 == ((uint8_t)26ULL));
                                                            if (!t261) {
                                                                goto gm_lb30;
                                                            }
                                                            uint32_t t262 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 8));
                                                            gm_l29 = t262;
                                                            {
                                                                void * t263 = gm_l0;
                                                                void * t264 = GM_LD(void *, ((uint8_t *)t263));
                                                                void * t265 = GM_LD(void *, (((uint8_t *)t264) + 616));
                                                                uint64_t t266 = GM_LD(uint64_t, ((((uint8_t *)t264) + 616) + 8));
                                                                uint32_t t267 = gm_l29;
                                                                if ((uintptr_t)t267 >= (uintptr_t)(t266)) gm_trap_index((uintptr_t)t267, t266, gm_src4tam33qo20j7, 209, 32);
                                                                memmove(((uint8_t *)&F.l30), (((uint8_t *)t265) + (uintptr_t)t267 * 40), 40);
                                                            }
                                                            {
                                                                void * t268 = (void *)((uint8_t *)&F.l24);
                                                                gm_b16_8 t269 = GM_LD(gm_b16_8, (((uint8_t *)&F.l30) + 24));
                                                                gm_tiilmfd16v3fc t270 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&F.l30));
                                                                gm_t1cs2fjnrqap1 t271;
                                                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t271 + 0), t270);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t271 + 24), t269);
                                                                gm_b0_1 t272 = gm_f_push_njfep1h((void *)NULL, cx, NULL, t268, &t271);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            goto gm_lb29;
                                                        }
gm_lb30:;
                                                        {
                                                            gm_tgeh6n0c7c8kb t273;
                                                            memset(&t273, 0, sizeof t273);
                                                            GM_ST(uint8_t, ((uint8_t *)&t273 + 0), ((uint8_t)0ULL));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                                            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t273);
                                                            goto gm_fdone;
                                                        }
                                                    }
gm_lb29:;
                                                    goto gm_lb27;
                                                }
gm_lb28:;
                                                {
                                                    uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                                                    uint8_t t275 = (uint8_t)(t274 == ((uint8_t)1ULL));
                                                    if (!t275) {
                                                        goto gm_lb31;
                                                    }
                                                    gm_b16_8 t276 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l27) + 8));
                                                    gm_l31 = t276;
                                                    void * t277 = GM_LD(void *, ((((uint8_t *)&gm_l27) + 8) + 16));
                                                    gm_l32 = t277;
                                                    uint64_t t278 = gm_l2;
                                                    void * t279 = gm_l0;
                                                    void * t280 = gm_l32;
                                                    gm_f_stack_expr_33aekgt((void *)&gm_l76, (void *)NULL, cx, NULL, t279, t280);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint8_t t281 = (uint8_t)!((((uint8_t *)&gm_l76))[0] != 0);
                                                    if (t281) {
                                                    } else {
                                                        gm_tgeh6n0c7c8kb t282 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l76) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                                        GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t282);
                                                        goto gm_fdone;
                                                    }
                                                    uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&gm_l76) + 8));
                                                    uint64_t t284 = (t278 > t283 ? t278 : t283);
                                                    gm_l2 = t284;
                                                    gm_b16_8 t285 = gm_l31;
                                                    gm_l33 = t285;
                                                    gm_l34 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t286 = gm_l34;
                                                            uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                            uint8_t t288 = (t286 < t287);
                                                            if (!t288) {
                                                                goto gm_lb32;
                                                            }
                                                            {
                                                                void * t289 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                                uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                                uint64_t t291 = gm_l34;
                                                                {
                                                                    {
                                                                        uint32_t t292 = GM_LD(uint32_t, (((uint8_t *)t289) + (uintptr_t)t291 * 4));
                                                                        gm_l35 = t292;
                                                                        {
                                                                            void * t293 = gm_l0;
                                                                            void * t294 = GM_LD(void *, ((uint8_t *)t293));
                                                                            void * t295 = GM_LD(void *, (((uint8_t *)t294) + 656));
                                                                            uint64_t t296 = GM_LD(uint64_t, ((((uint8_t *)t294) + 656) + 8));
                                                                            uint32_t t297 = gm_l35;
                                                                            if ((uintptr_t)t297 >= (uintptr_t)(t296)) gm_trap_index((uintptr_t)t297, t296, gm_src4tam33qo20j7, 215, 37);
                                                                            memmove(((uint8_t *)&F.l36), (((uint8_t *)t295) + (uintptr_t)t297 * 72), 72);
                                                                        }
                                                                        {
                                                                            void * t298 = (void *)((uint8_t *)&F.l24);
                                                                            gm_b16_8 t299 = GM_LD(gm_b16_8, (((uint8_t *)&F.l36) + 48));
                                                                            gm_tiilmfd16v3fc t300 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&F.l36));
                                                                            gm_t1cs2fjnrqap1 t301;
                                                                            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t301 + 0), t300);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t301 + 24), t299);
                                                                            gm_b0_1 t302 = gm_f_push_njfep1h((void *)NULL, cx, NULL, t298, &t301);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        goto gm_lb35;
                                                                    }
gm_lb36:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 214, 25);
                                                                }
gm_lb35:;
                                                            }
gm_lb34:;
                                                            uint64_t t303 = gm_l34;
                                                            uint64_t t304 = (uint64_t)((uint64_t)t303 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l34 = t304;
                                                        }
                                                    }
gm_lb32:;
                                                    goto gm_lb27;
                                                }
gm_lb31:;
                                                gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 205, 17);
                                            }
gm_lb27:;
                                            goto gm_lb25;
                                        }
gm_lb26:;
                                        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 204, 13);
                                    }
gm_lb25:;
                                }
gm_lb24:;
                                uint64_t t305 = gm_l26;
                                uint64_t t306 = (uint64_t)((uint64_t)t305 + (uint64_t)((uint64_t)1ULL));
                                gm_l26 = t306;
                            }
                        }
gm_lb22:;
                    }
                    {
                        {
                            {
                                uint8_t t307 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l23) + 24)) != 0);
                                if (!t307) {
                                    goto gm_lb38;
                                }
                                void * t308 = GM_LD(void *, (((uint8_t *)&F.l23) + 24));
                                gm_l37 = t308;
                                uint64_t t309 = gm_l2;
                                void * t310 = gm_l0;
                                void * t311 = gm_l37;
                                gm_f_stack_expr_33aekgt((void *)&gm_l77, (void *)NULL, cx, NULL, t310, t311);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t312 = (uint8_t)!((((uint8_t *)&gm_l77))[0] != 0);
                                if (t312) {
                                } else {
                                    gm_tgeh6n0c7c8kb t313 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l77) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                    GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t313);
                                    goto gm_fdone;
                                }
                                uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l77) + 8));
                                uint64_t t315 = (t309 > t314 ? t309 : t314);
                                gm_l2 = t315;
                                gm_b16_8 t316 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                gm_l38 = t316;
                                gm_l39 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t317 = gm_l39;
                                        uint64_t t318 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                        uint8_t t319 = (t317 < t318);
                                        if (!t319) {
                                            goto gm_lb39;
                                        }
                                        {
                                            void * t320 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                            uint64_t t321 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                            uint64_t t322 = gm_l39;
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l40), (((uint8_t *)t320) + (uintptr_t)t322 * 40), 40);
                                                    void * t323 = gm_l0;
                                                    void * t324 = GM_LD(void *, ((uint8_t *)t323));
                                                    void * t325 = GM_LD(void *, (((uint8_t *)t324) + 1160));
                                                    uint64_t t326 = GM_LD(uint64_t, ((((uint8_t *)t324) + 1160) + 8));
                                                    uint32_t t327 = GM_LD(uint32_t, ((uint8_t *)&F.l40));
                                                    if ((uintptr_t)t327 >= (uintptr_t)(t326)) gm_trap_index((uintptr_t)t327, t326, gm_src4tam33qo20j7, 226, 28);
                                                    gm_b16_8 t328 = GM_LD(gm_b16_8, ((((uint8_t *)t325) + (uintptr_t)t327 * 56) + 40));
                                                    gm_l41 = t328;
                                                    gm_b16_8 t329 = GM_LD(gm_b16_8, (((uint8_t *)&F.l40) + 24));
                                                    gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&t329));
                                                    gm_l42 = t330;
                                                    gm_l43 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t331 = gm_l43;
                                                            uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                            uint8_t t333 = (t331 < t332);
                                                            if (!t333) {
                                                                goto gm_lb44;
                                                            }
                                                            {
                                                                uint64_t t334 = gm_l43;
                                                                void * t335 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                                                uint64_t t336 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                uint64_t t337 = gm_l43;
                                                                uint32_t t338 = GM_LD(uint32_t, (((uint8_t *)t335) + (uintptr_t)t337 * 4));
                                                                gm_tn68el8d14vku t339;
                                                                GM_ST(uint32_t, (uint8_t *)&t339 + 12, 0);
                                                                GM_ST(uint64_t, ((uint8_t *)&t339 + 0), t334);
                                                                GM_ST(uint32_t, ((uint8_t *)&t339 + 8), t338);
                                                                gm_l78 = t339;
                                                                {
                                                                    {
                                                                        uint64_t t340 = GM_LD(uint64_t, ((uint8_t *)&gm_l78));
                                                                        gm_l44 = t340;
                                                                        uint32_t t341 = GM_LD(uint32_t, (((uint8_t *)&gm_l78) + 8));
                                                                        gm_l45 = t341;
                                                                        {
                                                                            {
                                                                                uint64_t t342 = gm_l44;
                                                                                uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                                                uint8_t t344 = (t342 < t343);
                                                                                if (!t344) {
                                                                                    goto gm_lb50;
                                                                                }
                                                                                void * t345 = GM_LD(void *, ((uint8_t *)&gm_l41));
                                                                                uint64_t t346 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                                                uint64_t t347 = gm_l44;
                                                                                gm_t9qkh0rsooc8d t348 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t345) + (uintptr_t)t347 * 56) + 16));
                                                                                uint8_t t349 = GM_LD(uint8_t, (((uint8_t *)&t348) + 0));
                                                                                uint8_t t350 = (uint8_t)((t349 == ((uint8_t)2ULL)));
                                                                                if (!t350) {
                                                                                    goto gm_lb50;
                                                                                }
                                                                                uint64_t t351 = gm_l2;
                                                                                void * t352 = gm_l0;
                                                                                uint32_t t353 = gm_l45;
                                                                                gm_t9qkh0rsooc8d t354;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t354 + 0), ((uint8_t)2ULL));
                                                                                gm_b16_8 t355 = gm_f_empty_slice_g3tddrb_2();
                                                                                gm_b16_8 t356 = GM_LD(gm_b16_8, ((uint8_t *)&t355));
                                                                                void * t357 = gm_l0;
                                                                                gm_b16_8 t358 = GM_LD(gm_b16_8, (((uint8_t *)t357) + 48));
                                                                                gm_b16_8 t359 = GM_LD(gm_b16_8, ((uint8_t *)&t358));
                                                                                void * t360 = gm_l1;
                                                                                gm_tl874t2atnlh3 t361 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t360) + 72));
                                                                                gm_f_stack_call_poqmlno((void *)&gm_l79, (void *)NULL, cx, NULL, t352, t353, t356, t359, t361);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                uint8_t t362 = (uint8_t)!((((uint8_t *)&gm_l79))[0] != 0);
                                                                                if (t362) {
                                                                                } else {
                                                                                    gm_tgeh6n0c7c8kb t363 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l79) + 8));
                                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                                                                    ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                                                                    GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t363);
                                                                                    goto gm_fdone;
                                                                                }
                                                                                uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&gm_l79) + 8));
                                                                                uint64_t t365 = (t351 > t364 ? t351 : t364);
                                                                                gm_l2 = t365;
                                                                                goto gm_lb49;
                                                                            }
gm_lb50:;
                                                                        }
gm_lb49:;
                                                                        goto gm_lb47;
                                                                    }
gm_lb48:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 227, 21);
                                                                }
gm_lb47:;
                                                            }
gm_lb46:;
                                                            uint64_t t366 = gm_l43;
                                                            uint64_t t367 = (uint64_t)((uint64_t)t366 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l43 = t367;
                                                        }
                                                    }
gm_lb44:;
                                                    goto gm_lb42;
                                                }
gm_lb43:;
                                                gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 225, 17);
                                            }
gm_lb42:;
                                        }
gm_lb41:;
                                        uint64_t t368 = gm_l39;
                                        uint64_t t369 = (uint64_t)((uint64_t)t368 + (uint64_t)((uint64_t)1ULL));
                                        gm_l39 = t369;
                                    }
                                }
gm_lb39:;
                                goto gm_lb37;
                            }
gm_lb38:;
                            void * t370 = gm_l0;
                            uint64_t t371 = GM_LD(uint64_t, ((((uint8_t *)t370) + 48) + 8));
                            gm_l46 = t371;
                            void * t372 = gm_l0;
                            void * t373 = (void *)(((uint8_t *)t372) + 48);
                            gm_b16_8 t374 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                            gm_b16_8 t375 = GM_LD(gm_b16_8, ((uint8_t *)&t374));
                            gm_b0_1 t376 = gm_f_extend_2kurgou((void *)NULL, cx, NULL, t373, t375);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t377 = gm_l0;
                            void * t378 = GM_LD(void *, (((uint8_t *)&F.l23) + 32));
                            gm_f_stack_expr_33aekgt((void *)&F.l47, (void *)NULL, cx, NULL, t377, t378);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t379 = gm_l0;
                            void * t380 = (void *)(((uint8_t *)t379) + 48);
                            uint64_t t381 = gm_l46;
                            gm_f_truncate_31h1fac(t380, t381);
                            uint64_t t382 = gm_l2;
                            uint8_t t383 = (uint8_t)!((((uint8_t *)&F.l47))[0] != 0);
                            if (t383) {
                            } else {
                                gm_tgeh6n0c7c8kb t384 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&F.l47) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t384);
                                goto gm_fdone;
                            }
                            uint64_t t385 = GM_LD(uint64_t, (((uint8_t *)&F.l47) + 8));
                            uint64_t t386 = (t382 > t385 ? t382 : t385);
                            gm_l2 = t386;
                        }
gm_lb37:;
                    }
                    {
                        goto gm_lb1;
                    }
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t387 = GM_LD(uint8_t, ((((uint8_t *)t80) + 8) + 0));
                    uint8_t t388 = (uint8_t)(t387 == ((uint8_t)47ULL));
                    if (!t388) {
                        goto gm_lb51;
                    }
                    void * t389 = GM_LD(void *, ((((uint8_t *)t80) + 8) + 8));
                    gm_l48 = t389;
                    void * t390 = gm_l0;
                    void * t391 = GM_LD(void *, (((uint8_t *)t390) + 8));
                    uint64_t t392 = GM_LD(uint64_t, ((((uint8_t *)t390) + 8) + 8));
                    uint64_t t393 = (uint64_t)((uint64_t)t392 - (uint64_t)((uint64_t)1ULL));
                    uint8_t t394 = (t393 < t392);
                    if (t394) {
                        gm_tha5675rv512q t395 = GM_LD(gm_tha5675rv512q, (((uint8_t *)t391) + (uintptr_t)t393 * 48));
                        GM_ST(uint8_t, (uint8_t *)&gm_l80 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l80 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l80 + 52, 0);
                        GM_ST(gm_tha5675rv512q, ((uint8_t *)&gm_l80), t395);
                        ((uint8_t *)&gm_l80)[48] = 1;
                    } else {
                        memset(&gm_l80, 0, sizeof gm_l80);
                    }
                    {
                        memmove(((uint8_t *)&gm_l81), ((uint8_t *)&gm_l80), 56);
                    }
                    uint8_t t396 = (uint8_t)((((uint8_t *)&gm_l81))[48] != 0);
                    if (t396) {
                        memmove(((uint8_t *)&F.l49), ((uint8_t *)&gm_l81), 48);
                    } else {
                        gm_tgeh6n0c7c8kb t397;
                        memset(&t397, 0, sizeof t397);
                        GM_ST(uint8_t, ((uint8_t *)&t397 + 0), ((uint8_t)0ULL));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                        GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t397);
                        goto gm_fdone;
                    }
                    {
                        void * t398 = gm_l0;
                        void * t399 = GM_LD(void *, ((uint8_t *)t398));
                        uint32_t t400 = GM_LD(uint32_t, ((uint8_t *)&F.l49));
                        gm_f_def_of_m512sbu((void *)&F.l50, t399, t400);
                    }
                    void * t401 = gm_l48;
                    gm_b16_8 t402 = GM_LD(gm_b16_8, ((uint8_t *)t401));
                    gm_l51 = t402;
                    gm_l52 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t403 = gm_l52;
                            uint64_t t404 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                            uint8_t t405 = (t403 < t404);
                            if (!t405) {
                                goto gm_lb52;
                            }
                            {
                                void * t406 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                uint64_t t407 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                uint64_t t408 = gm_l52;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l53), (((uint8_t *)t406) + (uintptr_t)t408 * 32), 32);
                                        {
                                            {
                                                uint8_t t409 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                                                uint8_t t410 = (uint8_t)(t409 == ((uint8_t)0ULL));
                                                if (!t410) {
                                                    goto gm_lb58;
                                                }
                                                uint32_t t411 = GM_LD(uint32_t, (((uint8_t *)&gm_l53) + 8));
                                                gm_l54 = t411;
                                                uint8_t t412 = (uint8_t)(GM_LD(void *, ((((uint8_t *)&gm_l53) + 8) + 8)) != 0);
                                                if (!t412) {
                                                    goto gm_lb58;
                                                }
                                                void * t413 = GM_LD(void *, ((((uint8_t *)&gm_l53) + 8) + 8));
                                                gm_l55 = t413;
                                                void * t414 = GM_LD(void *, (((uint8_t *)&F.l50) + 24));
                                                uint64_t t415 = GM_LD(uint64_t, ((((uint8_t *)&F.l50) + 24) + 8));
                                                uint32_t t416 = gm_l54;
                                                if ((uintptr_t)t416 >= (uintptr_t)(t415)) gm_trap_index((uintptr_t)t416, t415, gm_src4tam33qo20j7, 246, 28);
                                                uint8_t t417 = GM_LD(uint8_t, ((((uint8_t *)t414) + (uintptr_t)t416 * 40) + 20));
                                                uint8_t t418 = (uint8_t)!t417;
                                                if (t418) {
                                                    {
                                                        {
                                                            void * t419 = gm_l0;
                                                            void * t420 = gm_l55;
                                                            gm_t9805qtonbsag t421 = gm_f_stack_target_7vr78v6(t419, t420);
                                                            gm_l82 = t421;
                                                            uint8_t t422 = (uint8_t)((((uint8_t *)&gm_l82))[4] != 0);
                                                            if (!t422) {
                                                                goto gm_lb60;
                                                            }
                                                            uint32_t t423 = GM_LD(uint32_t, ((uint8_t *)&gm_l82));
                                                            gm_l56 = t423;
                                                            void * t424 = gm_l0;
                                                            void * t425 = GM_LD(void *, (((uint8_t *)t424) + 8));
                                                            uint64_t t426 = GM_LD(uint64_t, ((((uint8_t *)t424) + 8) + 8));
                                                            void * t427 = gm_l0;
                                                            uint64_t t428 = GM_LD(uint64_t, ((((uint8_t *)t427) + 8) + 8));
                                                            uint64_t x431 = t428;
                                                            uint64_t r429 = (uint64_t)(x431 - ((uint64_t)1ULL)); bool o430 = r429 > x431;
                                                            if (o430) gm_trap("integer overflow in `-`", gm_src4tam33qo20j7, 248, 45);
                                                            uint64_t t432 = r429;
                                                            if ((uintptr_t)t432 >= (uintptr_t)(t426)) gm_trap_index((uintptr_t)t432, t426, gm_src4tam33qo20j7, 248, 38);
                                                            void * t433 = (void *)((((uint8_t *)t425) + (uintptr_t)t432 * 48) + 8);
                                                            uint32_t t434 = gm_l54;
                                                            uint32_t t435 = gm_l56;
                                                            gm_b0_1 t436 = gm_f_bind_fn_pefln9r((void *)NULL, cx, NULL, t433, t434, t435);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb59;
                                                        }
gm_lb60:;
                                                    }
gm_lb59:;
                                                }
                                                goto gm_lb57;
                                            }
gm_lb58:;
                                        }
gm_lb57:;
                                        goto gm_lb55;
                                    }
gm_lb56:;
                                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 244, 13);
                                }
gm_lb55:;
                            }
gm_lb54:;
                            uint64_t t437 = gm_l52;
                            uint64_t t438 = (uint64_t)((uint64_t)t437 + (uint64_t)((uint64_t)1ULL));
                            gm_l52 = t438;
                        }
                    }
gm_lb52:;
                    void * t439 = gm_l1;
                    gm_b16_8 t440 = gm_f_stack_children_dedraea((void *)NULL, cx, NULL, t439);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l57 = t440;
                    gm_l58 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t441 = gm_l58;
                            uint64_t t442 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                            uint8_t t443 = (t441 < t442);
                            if (!t443) {
                                goto gm_lb61;
                            }
                            {
                                void * t444 = GM_LD(void *, ((uint8_t *)&gm_l57));
                                uint64_t t445 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                                uint64_t t446 = gm_l58;
                                {
                                    {
                                        void * t447 = GM_LD(void *, (((uint8_t *)t444) + (uintptr_t)t446 * 8));
                                        gm_l59 = t447;
                                        uint64_t t448 = gm_l2;
                                        void * t449 = gm_l0;
                                        void * t450 = gm_l59;
                                        gm_f_stack_expr_33aekgt((void *)&gm_l83, (void *)NULL, cx, NULL, t449, t450);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t451 = (uint8_t)!((((uint8_t *)&gm_l83))[0] != 0);
                                        if (t451) {
                                        } else {
                                            gm_tgeh6n0c7c8kb t452 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l83) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t452);
                                            goto gm_fdone;
                                        }
                                        uint64_t t453 = GM_LD(uint64_t, (((uint8_t *)&gm_l83) + 8));
                                        uint64_t t454 = (t448 > t453 ? t448 : t453);
                                        gm_l2 = t454;
                                        goto gm_lb64;
                                    }
gm_lb65:;
                                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 253, 13);
                                }
gm_lb64:;
                            }
gm_lb63:;
                            uint64_t t455 = gm_l58;
                            uint64_t t456 = (uint64_t)((uint64_t)t455 + (uint64_t)((uint64_t)1ULL));
                            gm_l58 = t456;
                        }
                    }
gm_lb61:;
                    goto gm_lb1;
                }
gm_lb51:;
            }
            {
                {
                    void * t457 = gm_l1;
                    gm_b16_8 t458 = gm_f_stack_children_dedraea((void *)NULL, cx, NULL, t457);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l60 = t458;
                    gm_l61 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t459 = gm_l61;
                            uint64_t t460 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                            uint8_t t461 = (t459 < t460);
                            if (!t461) {
                                goto gm_lb67;
                            }
                            {
                                void * t462 = GM_LD(void *, ((uint8_t *)&gm_l60));
                                uint64_t t463 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                                uint64_t t464 = gm_l61;
                                {
                                    {
                                        void * t465 = GM_LD(void *, (((uint8_t *)t462) + (uintptr_t)t464 * 8));
                                        gm_l62 = t465;
                                        uint64_t t466 = gm_l2;
                                        void * t467 = gm_l0;
                                        void * t468 = gm_l62;
                                        gm_f_stack_expr_33aekgt((void *)&gm_l84, (void *)NULL, cx, NULL, t467, t468);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t469 = (uint8_t)!((((uint8_t *)&gm_l84))[0] != 0);
                                        if (t469) {
                                        } else {
                                            gm_tgeh6n0c7c8kb t470 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l84) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t470);
                                            goto gm_fdone;
                                        }
                                        uint64_t t471 = GM_LD(uint64_t, (((uint8_t *)&gm_l84) + 8));
                                        uint64_t t472 = (t466 > t471 ? t466 : t471);
                                        gm_l2 = t472;
                                        goto gm_lb70;
                                    }
gm_lb71:;
                                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 256, 13);
                                }
gm_lb70:;
                            }
gm_lb69:;
                            uint64_t t473 = gm_l61;
                            uint64_t t474 = (uint64_t)((uint64_t)t473 + (uint64_t)((uint64_t)1ULL));
                            gm_l61 = t474;
                        }
                    }
gm_lb67:;
                    goto gm_lb1;
                }
gm_lb66:;
                gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 170, 5);
            }
        }
gm_lb1:;
    }
    {
        uint64_t t475 = gm_l2;
        memset(&(*(gm_toabfckqu3onu *)gm_out), 0, sizeof (*(gm_toabfckqu3onu *)gm_out));
        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 0;
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t475);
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
__attribute__((aligned(4))) void gm_f_stack_expr_33aekgt_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_stack_expr_33aekgt F;
    void * gm_l0; /* a */
    void * gm_l1; /* e */
    uint64_t gm_l2; /* m */
    gm_b16_8 gm_l4; /* args */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    uint64_t gm_l8; /* c */
    uint32_t gm_l9; /* g */
    void * gm_l10; /* f */
    uint32_t gm_l11; /* g */
    gm_tiilmfd16v3fc gm_l12; /* eref */
    uint32_t gm_l13; /* op */
    void * gm_l14; /* w */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* i */
    uint64_t gm_l18; /* c */
    void * gm_l19; /* f */
    uint32_t gm_l20; /* g */
    gm_tiilmfd16v3fc gm_l21; /* eref */
    uint32_t gm_l22; /* op */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    gm_t4lnf71mruqpt gm_l27; /* h */
    void * gm_l28; /* x */
    uint32_t gm_l29; /* id */
    gm_b16_8 gm_l31; /* decls */
    void * gm_l32; /* value */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint32_t gm_l35; /* d */
    void * gm_l37; /* stack */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    gm_b16_8 gm_l41; /* ops */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint64_t gm_l44; /* op */
    uint32_t gm_l45; /* c */
    uint64_t gm_l46; /* depth */
    void * gm_l48; /* b */
    gm_b16_8 gm_l51; /* <tmp> */
    uint64_t gm_l52; /* <tmp> */
    gm_trcmmd12cefb1 gm_l53; /* st */
    uint32_t gm_l54; /* local */
    void * gm_l55; /* init */
    uint32_t gm_l56; /* t */
    gm_b16_8 gm_l57; /* <tmp> */
    uint64_t gm_l58; /* <tmp> */
    void * gm_l59; /* c */
    gm_b16_8 gm_l60; /* <tmp> */
    uint64_t gm_l61; /* <tmp> */
    void * gm_l62; /* c */
    GM_STACK_CHECK(&F, 5306u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_toabfckqu3onu gm_l63;
    gm_toabfckqu3onu gm_l64;
    gm_toabfckqu3onu gm_l65;
    gm_t9805qtonbsag gm_l66;
    gm_toabfckqu3onu gm_l67;
    gm_toabfckqu3onu gm_l68;
    gm_toabfckqu3onu gm_l69;
    gm_toabfckqu3onu gm_l70;
    gm_t9805qtonbsag gm_l71;
    gm_toabfckqu3onu gm_l72;
    gm_toabfckqu3onu gm_l73;
    gm_toabfckqu3onu gm_l74;
    gm_tlehlk3mrhb8h gm_l75;
    gm_toabfckqu3onu gm_l76;
    gm_toabfckqu3onu gm_l77;
    gm_tn68el8d14vku gm_l78;
    gm_toabfckqu3onu gm_l79;
    gm_tijr008e33o2m gm_l80;
    gm_tijr008e33o2m gm_l81;
    gm_t9805qtonbsag gm_l82;
    gm_toabfckqu3onu gm_l83;
    gm_toabfckqu3onu gm_l84;
    {
        void * t73 = gm_l0;
        void * t74 = GM_LD(void *, ((uint8_t *)t73));
        void * t75 = (void *)(((uint8_t *)t74) + 8);
        void * t76 = gm_l1;
        gm_t88rcucg1b7uk t77 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t76));
        uint8_t t78 = gm_f_mentions_error_37knu7r(t75, GM_CONV(gm_csguankko4lmhd, t77));
        if (t78) {
            gm_tgeh6n0c7c8kb t79;
            memset(&t79, 0, sizeof t79);
            GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)0ULL));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t79);
            goto gm_fdone;
        }
        gm_l2 = ((uint64_t)0ULL);
        void * t80 = gm_l1;
        {
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, ((((uint8_t *)t80) + 8) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)35ULL));
                    if (!t82) {
                        goto gm_lb2;
                    }
                    memmove(((uint8_t *)&F.l3), ((((uint8_t *)t80) + 8) + 8), 40);
                    gm_b16_8 t83 = GM_LD(gm_b16_8, (((((uint8_t *)t80) + 8) + 8) + 40));
                    gm_l4 = t83;
                    gm_l6 = ((uint64_t)0ULL);
                    uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    gm_l5 = t84;
                    {
                        for (;;) {
                            uint64_t t85 = gm_l6;
                            uint64_t t86 = gm_l5;
                            uint8_t t87 = (t85 < t86);
                            if (!t87) {
                                goto gm_lb3;
                            }
                            {
                                {
                                    {
                                        uint64_t t88 = gm_l6;
                                        gm_l7 = t88;
                                        uint64_t t89 = gm_l2;
                                        void * t90 = gm_l0;
                                        void * t91 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                        uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                        uint64_t t93 = gm_l7;
                                        void * t94 = (void *)(((uint8_t *)t91) + (uintptr_t)t93 * 88);
                                        gm_f_stack_expr_33aekgt_sso7d0d((void *)&gm_l63, (void *)NULL, cx, NULL, t90, t94);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t95 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                                        if (t95) {
                                        } else {
                                            gm_tgeh6n0c7c8kb t96 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l63) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t96);
                                            goto gm_fdone;
                                        }
                                        uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l63) + 8));
                                        uint64_t t98 = (t89 > t97 ? t89 : t97);
                                        gm_l2 = t98;
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 172, 13);
                                }
gm_lb6:;
                            }
gm_lb5:;
                            uint64_t t99 = gm_l6;
                            uint64_t t100 = (uint64_t)((uint64_t)t99 + (uint64_t)((uint64_t)1ULL));
                            gm_l6 = t100;
                        }
                    }
gm_lb3:;
                    gm_l8 = ((uint64_t)0ULL);
                    {
                        {
                            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)0ULL));
                            if (!t102) {
                                goto gm_lb9;
                            }
                            uint32_t t103 = GM_LD(uint32_t, (((uint8_t *)&F.l3) + 8));
                            gm_l9 = t103;
                            void * t104 = gm_l0;
                            uint32_t t105 = gm_l9;
                            gm_b16_8 t106 = gm_l4;
                            gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                            void * t108 = gm_l0;
                            gm_b16_8 t109 = GM_LD(gm_b16_8, (((uint8_t *)t108) + 48));
                            gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                            void * t111 = gm_l1;
                            gm_tl874t2atnlh3 t112 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t111) + 72));
                            gm_f_stack_call_poqmlno_sso7d0d((void *)&gm_l64, (void *)NULL, cx, NULL, t104, t105, t107, t110, t112);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t113 = (uint8_t)!((((uint8_t *)&gm_l64))[0] != 0);
                            if (t113) {
                            } else {
                                gm_tgeh6n0c7c8kb t114 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l64) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t114);
                                goto gm_fdone;
                            }
                            uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l64) + 8));
                            gm_l8 = t115;
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t117 = (uint8_t)(t116 == ((uint8_t)2ULL));
                            if (!t117) {
                                goto gm_lb10;
                            }
                            void * t118 = GM_LD(void *, (((uint8_t *)&F.l3) + 8));
                            gm_l10 = t118;
                            {
                                uint64_t t119 = gm_l2;
                                void * t120 = gm_l0;
                                void * t121 = gm_l10;
                                gm_f_stack_expr_33aekgt_sso7d0d((void *)&gm_l65, (void *)NULL, cx, NULL, t120, t121);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t122 = (uint8_t)!((((uint8_t *)&gm_l65))[0] != 0);
                                if (t122) {
                                } else {
                                    gm_tgeh6n0c7c8kb t123 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l65) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                    GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t123);
                                    goto gm_fdone;
                                }
                                uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l65) + 8));
                                uint64_t t125 = (t119 > t124 ? t119 : t124);
                                gm_l2 = t125;
                            }
                            void * t126 = gm_l0;
                            void * t127 = gm_l10;
                            gm_t9805qtonbsag t128 = gm_f_stack_target_7vr78v6(t126, t127);
                            gm_l66 = t128;
                            uint8_t t129 = (uint8_t)((((uint8_t *)&gm_l66))[4] != 0);
                            if (t129) {
                                uint32_t t130 = GM_LD(uint32_t, ((uint8_t *)&gm_l66));
                                gm_l11 = t130;
                            } else {
                                void * t131 = gm_l1;
                                gm_tl874t2atnlh3 t132 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t131) + 72));
                                gm_b16_8 t133;
                                GM_ST(void *, (uint8_t *)&t133, (void *)(gm_sg0997vvtiund));
                                GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(64));
                                gm_tbgd14esf0jvi t134;
                                GM_ST(uint32_t, (uint8_t *)&t134 + 12, 0);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t134 + 0), t132);
                                GM_ST(gm_b16_8, ((uint8_t *)&t134 + 16), t133);
                                gm_tgeh6n0c7c8kb t135;
                                GM_ST(uint8_t, (uint8_t *)&t135 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t135 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t135 + 8), t134);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t135);
                                goto gm_fdone;
                            }
                            {
                                void * t136 = gm_l0;
                                uint32_t t137 = gm_l11;
                                gm_b16_8 t138 = gm_l4;
                                gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&t138));
                                void * t140 = gm_l0;
                                gm_b16_8 t141 = GM_LD(gm_b16_8, (((uint8_t *)t140) + 48));
                                gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&t141));
                                void * t143 = gm_l1;
                                gm_tl874t2atnlh3 t144 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t143) + 72));
                                gm_f_stack_call_poqmlno_sso7d0d((void *)&gm_l67, (void *)NULL, cx, NULL, t136, t137, t139, t142, t144);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t145 = (uint8_t)!((((uint8_t *)&gm_l67))[0] != 0);
                            if (t145) {
                            } else {
                                gm_tgeh6n0c7c8kb t146 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l67) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t146);
                                goto gm_fdone;
                            }
                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l67) + 8));
                            gm_l8 = t147;
                            goto gm_lb8;
                        }
gm_lb10:;
                        {
                            uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t149 = (uint8_t)(t148 == ((uint8_t)1ULL));
                            if (!t149) {
                                goto gm_lb11;
                            }
                            {
                                memmove(((uint8_t *)&gm_l12), (((uint8_t *)&F.l3) + 8), 24);
                            }
                            uint32_t t150 = GM_LD(uint32_t, ((((uint8_t *)&F.l3) + 8) + 24));
                            gm_l13 = t150;
                            {
                                void * t151 = gm_l0;
                                void * t152 = (void *)((uint8_t *)&gm_l12);
                                uint32_t t153 = gm_l13;
                                gm_b16_8 t154 = gm_l4;
                                gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&t154));
                                void * t156 = gm_l1;
                                gm_tl874t2atnlh3 t157 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t156) + 72));
                                gm_f_stack_perform_soivemm_sso7d0d((void *)&gm_l68, (void *)NULL, cx, NULL, t151, t152, t153, t155, t157);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t158 = (uint8_t)!((((uint8_t *)&gm_l68))[0] != 0);
                            if (t158) {
                            } else {
                                gm_tgeh6n0c7c8kb t159 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l68) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t159);
                                goto gm_fdone;
                            }
                            uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&gm_l68) + 8));
                            gm_l8 = t160;
                            goto gm_lb8;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 174, 13);
                    }
gm_lb8:;
                    uint64_t t161 = gm_l2;
                    uint64_t t162 = gm_l8;
                    uint64_t t163 = (t161 > t162 ? t161 : t162);
                    gm_l2 = t163;
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t164 = GM_LD(uint8_t, ((((uint8_t *)t80) + 8) + 0));
                    uint8_t t165 = (uint8_t)(t164 == ((uint8_t)56ULL));
                    if (!t165) {
                        goto gm_lb12;
                    }
                    void * t166 = GM_LD(void *, ((((uint8_t *)t80) + 8) + 8));
                    gm_l14 = t166;
                    gm_l16 = ((uint64_t)0ULL);
                    void * t167 = gm_l14;
                    uint64_t t168 = GM_LD(uint64_t, ((((uint8_t *)t167) + 72) + 8));
                    gm_l15 = t168;
                    {
                        for (;;) {
                            uint64_t t169 = gm_l16;
                            uint64_t t170 = gm_l15;
                            uint8_t t171 = (t169 < t170);
                            if (!t171) {
                                goto gm_lb13;
                            }
                            {
                                {
                                    {
                                        uint64_t t172 = gm_l16;
                                        gm_l17 = t172;
                                        uint64_t t173 = gm_l2;
                                        void * t174 = gm_l0;
                                        void * t175 = gm_l14;
                                        void * t176 = GM_LD(void *, (((uint8_t *)t175) + 72));
                                        uint64_t t177 = GM_LD(uint64_t, ((((uint8_t *)t175) + 72) + 8));
                                        uint64_t t178 = gm_l17;
                                        if ((uintptr_t)t178 >= (uintptr_t)(t177)) gm_trap_index((uintptr_t)t178, t177, gm_src4tam33qo20j7, 188, 67);
                                        void * t179 = (void *)(((uint8_t *)t176) + (uintptr_t)t178 * 88);
                                        gm_f_stack_expr_33aekgt_sso7d0d((void *)&gm_l69, (void *)NULL, cx, NULL, t174, t179);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t180 = (uint8_t)!((((uint8_t *)&gm_l69))[0] != 0);
                                        if (t180) {
                                        } else {
                                            gm_tgeh6n0c7c8kb t181 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l69) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t181);
                                            goto gm_fdone;
                                        }
                                        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l69) + 8));
                                        uint64_t t183 = (t173 > t182 ? t173 : t182);
                                        gm_l2 = t183;
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 188, 13);
                                }
gm_lb16:;
                            }
gm_lb15:;
                            uint64_t t184 = gm_l16;
                            uint64_t t185 = (uint64_t)((uint64_t)t184 + (uint64_t)((uint64_t)1ULL));
                            gm_l16 = t185;
                        }
                    }
gm_lb13:;
                    gm_l18 = ((uint64_t)0ULL);
                    void * t186 = gm_l14;
                    {
                        {
                            uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)t186) + 0));
                            uint8_t t188 = (uint8_t)(t187 == ((uint8_t)1ULL));
                            if (!t188) {
                                goto gm_lb19;
                            }
                            void * t189 = GM_LD(void *, (((uint8_t *)t186) + 8));
                            gm_l19 = t189;
                            {
                                uint64_t t190 = gm_l2;
                                void * t191 = gm_l0;
                                void * t192 = gm_l19;
                                gm_f_stack_expr_33aekgt_sso7d0d((void *)&gm_l70, (void *)NULL, cx, NULL, t191, t192);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t193 = (uint8_t)!((((uint8_t *)&gm_l70))[0] != 0);
                                if (t193) {
                                } else {
                                    gm_tgeh6n0c7c8kb t194 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l70) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                    GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t194);
                                    goto gm_fdone;
                                }
                                uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&gm_l70) + 8));
                                uint64_t t196 = (t190 > t195 ? t190 : t195);
                                gm_l2 = t196;
                            }
                            void * t197 = gm_l0;
                            void * t198 = gm_l19;
                            gm_t9805qtonbsag t199 = gm_f_stack_target_7vr78v6(t197, t198);
                            gm_l71 = t199;
                            uint8_t t200 = (uint8_t)((((uint8_t *)&gm_l71))[4] != 0);
                            if (t200) {
                                uint32_t t201 = GM_LD(uint32_t, ((uint8_t *)&gm_l71));
                                gm_l20 = t201;
                            } else {
                                void * t202 = gm_l1;
                                gm_tl874t2atnlh3 t203 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t202) + 72));
                                gm_b16_8 t204;
                                GM_ST(void *, (uint8_t *)&t204, (void *)(gm_s2sodn6uclrlt));
                                GM_ST(uintptr_t, (uint8_t *)&t204 + 8, (uintptr_t)(62));
                                gm_tbgd14esf0jvi t205;
                                GM_ST(uint32_t, (uint8_t *)&t205 + 12, 0);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t205 + 0), t203);
                                GM_ST(gm_b16_8, ((uint8_t *)&t205 + 16), t204);
                                gm_tgeh6n0c7c8kb t206;
                                GM_ST(uint8_t, (uint8_t *)&t206 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t206 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t206 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t206 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t206 + 8), t205);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t206);
                                goto gm_fdone;
                            }
                            {
                                void * t207 = gm_l0;
                                uint32_t t208 = gm_l20;
                                gm_b16_8 t209 = gm_f_empty_slice_g3tddrb_2();
                                gm_b16_8 t210 = GM_LD(gm_b16_8, ((uint8_t *)&t209));
                                void * t211 = gm_l0;
                                gm_b16_8 t212 = GM_LD(gm_b16_8, (((uint8_t *)t211) + 48));
                                gm_b16_8 t213 = GM_LD(gm_b16_8, ((uint8_t *)&t212));
                                void * t214 = gm_l1;
                                gm_tl874t2atnlh3 t215 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t214) + 72));
                                gm_f_stack_call_poqmlno_sso7d0d((void *)&gm_l72, (void *)NULL, cx, NULL, t207, t208, t210, t213, t215);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t216 = (uint8_t)!((((uint8_t *)&gm_l72))[0] != 0);
                            if (t216) {
                            } else {
                                gm_tgeh6n0c7c8kb t217 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l72) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t217);
                                goto gm_fdone;
                            }
                            uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)&gm_l72) + 8));
                            gm_l18 = t218;
                            goto gm_lb18;
                        }
gm_lb19:;
                        {
                            uint8_t t219 = GM_LD(uint8_t, (((uint8_t *)t186) + 0));
                            uint8_t t220 = (uint8_t)(t219 == ((uint8_t)0ULL));
                            if (!t220) {
                                goto gm_lb20;
                            }
                            {
                                memmove(((uint8_t *)&gm_l21), (((uint8_t *)t186) + 8), 24);
                            }
                            uint32_t t221 = GM_LD(uint32_t, ((((uint8_t *)t186) + 8) + 24));
                            gm_l22 = t221;
                            {
                                void * t222 = gm_l0;
                                void * t223 = (void *)((uint8_t *)&gm_l21);
                                uint32_t t224 = gm_l22;
                                gm_b16_8 t225 = gm_f_empty_slice_g3tddrb_2();
                                gm_b16_8 t226 = GM_LD(gm_b16_8, ((uint8_t *)&t225));
                                void * t227 = gm_l1;
                                gm_tl874t2atnlh3 t228 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t227) + 72));
                                gm_f_stack_perform_soivemm_sso7d0d((void *)&gm_l73, (void *)NULL, cx, NULL, t222, t223, t224, t226, t228);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t229 = (uint8_t)!((((uint8_t *)&gm_l73))[0] != 0);
                            if (t229) {
                            } else {
                                gm_tgeh6n0c7c8kb t230 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l73) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t230);
                                goto gm_fdone;
                            }
                            uint64_t t231 = GM_LD(uint64_t, (((uint8_t *)&gm_l73) + 8));
                            gm_l18 = t231;
                            goto gm_lb18;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 190, 13);
                    }
gm_lb18:;
                    uint64_t t232 = gm_l2;
                    uint64_t t233 = gm_l18;
                    uint64_t t234 = (t232 > t233 ? t232 : t233);
                    gm_l2 = t234;
                    goto gm_lb1;
                }
gm_lb12:;
            }
            {
                {
                    {
                        uint8_t t235 = GM_LD(uint8_t, ((((uint8_t *)t80) + 8) + 0));
                        uint8_t t236 = (uint8_t)(t235 == ((uint8_t)60ULL));
                        if (!t236) {
                            goto gm_lb21;
                        }
                        memmove(((uint8_t *)&F.l23), ((((uint8_t *)t80) + 8) + 8), 40);
                        gm_trqfvmjtt4sij t237;
                        gm_f_list_o00nc4s_sso7d0d((void *)&t237, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l24 = t237;
                        gm_b16_8 t238 = GM_LD(gm_b16_8, (((uint8_t *)&F.l23) + 8));
                        gm_l25 = t238;
                        gm_l26 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t239 = gm_l26;
                                uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                uint8_t t241 = (t239 < t240);
                                if (!t241) {
                                    goto gm_lb22;
                                }
                                {
                                    void * t242 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                    uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                    uint64_t t244 = gm_l26;
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l27), (((uint8_t *)t242) + (uintptr_t)t244 * 32), 32);
                                            {
                                                {
                                                    uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                                                    uint8_t t246 = (uint8_t)(t245 == ((uint8_t)0ULL));
                                                    if (!t246) {
                                                        goto gm_lb28;
                                                    }
                                                    void * t247 = GM_LD(void *, (((uint8_t *)&gm_l27) + 8));
                                                    gm_l28 = t247;
                                                    uint64_t t248 = gm_l2;
                                                    void * t249 = gm_l0;
                                                    void * t250 = gm_l28;
                                                    gm_f_stack_expr_33aekgt_sso7d0d((void *)&gm_l74, (void *)NULL, cx, NULL, t249, t250);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint8_t t251 = (uint8_t)!((((uint8_t *)&gm_l74))[0] != 0);
                                                    if (t251) {
                                                    } else {
                                                        gm_tgeh6n0c7c8kb t252 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l74) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                                        GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t252);
                                                        goto gm_fdone;
                                                    }
                                                    uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&gm_l74) + 8));
                                                    uint64_t t254 = (t248 > t253 ? t248 : t253);
                                                    gm_l2 = t254;
                                                    {
                                                        {
                                                            {
                                                                void * t255 = gm_l0;
                                                                void * t256 = GM_LD(void *, ((uint8_t *)t255));
                                                                void * t257 = (void *)(((uint8_t *)t256) + 8);
                                                                void * t258 = gm_l28;
                                                                gm_t88rcucg1b7uk t259 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t258));
                                                                gm_f_kind_jcnt4hm((void *)&gm_l75, t257, GM_CONV(gm_csguankko4lmhd, t259));
                                                            }
                                                            uint8_t t260 = GM_LD(uint8_t, (((uint8_t *)&gm_l75) + 0));
                                                            uint8_t t261 = (uint8_t)(t260 == ((uint8_t)26ULL));
                                                            if (!t261) {
                                                                goto gm_lb30;
                                                            }
                                                            uint32_t t262 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 8));
                                                            gm_l29 = t262;
                                                            {
                                                                void * t263 = gm_l0;
                                                                void * t264 = GM_LD(void *, ((uint8_t *)t263));
                                                                void * t265 = GM_LD(void *, (((uint8_t *)t264) + 616));
                                                                uint64_t t266 = GM_LD(uint64_t, ((((uint8_t *)t264) + 616) + 8));
                                                                uint32_t t267 = gm_l29;
                                                                if ((uintptr_t)t267 >= (uintptr_t)(t266)) gm_trap_index((uintptr_t)t267, t266, gm_src4tam33qo20j7, 209, 32);
                                                                memmove(((uint8_t *)&F.l30), (((uint8_t *)t265) + (uintptr_t)t267 * 40), 40);
                                                            }
                                                            {
                                                                void * t268 = (void *)((uint8_t *)&F.l24);
                                                                gm_b16_8 t269 = GM_LD(gm_b16_8, (((uint8_t *)&F.l30) + 24));
                                                                gm_tiilmfd16v3fc t270 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&F.l30));
                                                                gm_t1cs2fjnrqap1 t271;
                                                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t271 + 0), t270);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t271 + 24), t269);
                                                                gm_b0_1 t272 = gm_f_push_njfep1h_sso7d0d((void *)NULL, cx, NULL, t268, &t271);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            goto gm_lb29;
                                                        }
gm_lb30:;
                                                        {
                                                            gm_tgeh6n0c7c8kb t273;
                                                            memset(&t273, 0, sizeof t273);
                                                            GM_ST(uint8_t, ((uint8_t *)&t273 + 0), ((uint8_t)0ULL));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                                            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t273);
                                                            goto gm_fdone;
                                                        }
                                                    }
gm_lb29:;
                                                    goto gm_lb27;
                                                }
gm_lb28:;
                                                {
                                                    uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                                                    uint8_t t275 = (uint8_t)(t274 == ((uint8_t)1ULL));
                                                    if (!t275) {
                                                        goto gm_lb31;
                                                    }
                                                    gm_b16_8 t276 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l27) + 8));
                                                    gm_l31 = t276;
                                                    void * t277 = GM_LD(void *, ((((uint8_t *)&gm_l27) + 8) + 16));
                                                    gm_l32 = t277;
                                                    uint64_t t278 = gm_l2;
                                                    void * t279 = gm_l0;
                                                    void * t280 = gm_l32;
                                                    gm_f_stack_expr_33aekgt_sso7d0d((void *)&gm_l76, (void *)NULL, cx, NULL, t279, t280);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint8_t t281 = (uint8_t)!((((uint8_t *)&gm_l76))[0] != 0);
                                                    if (t281) {
                                                    } else {
                                                        gm_tgeh6n0c7c8kb t282 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l76) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                                        GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t282);
                                                        goto gm_fdone;
                                                    }
                                                    uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&gm_l76) + 8));
                                                    uint64_t t284 = (t278 > t283 ? t278 : t283);
                                                    gm_l2 = t284;
                                                    gm_b16_8 t285 = gm_l31;
                                                    gm_l33 = t285;
                                                    gm_l34 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t286 = gm_l34;
                                                            uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                            uint8_t t288 = (t286 < t287);
                                                            if (!t288) {
                                                                goto gm_lb32;
                                                            }
                                                            {
                                                                void * t289 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                                uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                                uint64_t t291 = gm_l34;
                                                                {
                                                                    {
                                                                        uint32_t t292 = GM_LD(uint32_t, (((uint8_t *)t289) + (uintptr_t)t291 * 4));
                                                                        gm_l35 = t292;
                                                                        {
                                                                            void * t293 = gm_l0;
                                                                            void * t294 = GM_LD(void *, ((uint8_t *)t293));
                                                                            void * t295 = GM_LD(void *, (((uint8_t *)t294) + 656));
                                                                            uint64_t t296 = GM_LD(uint64_t, ((((uint8_t *)t294) + 656) + 8));
                                                                            uint32_t t297 = gm_l35;
                                                                            if ((uintptr_t)t297 >= (uintptr_t)(t296)) gm_trap_index((uintptr_t)t297, t296, gm_src4tam33qo20j7, 215, 37);
                                                                            memmove(((uint8_t *)&F.l36), (((uint8_t *)t295) + (uintptr_t)t297 * 72), 72);
                                                                        }
                                                                        {
                                                                            void * t298 = (void *)((uint8_t *)&F.l24);
                                                                            gm_b16_8 t299 = GM_LD(gm_b16_8, (((uint8_t *)&F.l36) + 48));
                                                                            gm_tiilmfd16v3fc t300 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&F.l36));
                                                                            gm_t1cs2fjnrqap1 t301;
                                                                            GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t301 + 0), t300);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t301 + 24), t299);
                                                                            gm_b0_1 t302 = gm_f_push_njfep1h_sso7d0d((void *)NULL, cx, NULL, t298, &t301);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        goto gm_lb35;
                                                                    }
gm_lb36:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 214, 25);
                                                                }
gm_lb35:;
                                                            }
gm_lb34:;
                                                            uint64_t t303 = gm_l34;
                                                            uint64_t t304 = (uint64_t)((uint64_t)t303 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l34 = t304;
                                                        }
                                                    }
gm_lb32:;
                                                    goto gm_lb27;
                                                }
gm_lb31:;
                                                gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 205, 17);
                                            }
gm_lb27:;
                                            goto gm_lb25;
                                        }
gm_lb26:;
                                        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 204, 13);
                                    }
gm_lb25:;
                                }
gm_lb24:;
                                uint64_t t305 = gm_l26;
                                uint64_t t306 = (uint64_t)((uint64_t)t305 + (uint64_t)((uint64_t)1ULL));
                                gm_l26 = t306;
                            }
                        }
gm_lb22:;
                    }
                    {
                        {
                            {
                                uint8_t t307 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l23) + 24)) != 0);
                                if (!t307) {
                                    goto gm_lb38;
                                }
                                void * t308 = GM_LD(void *, (((uint8_t *)&F.l23) + 24));
                                gm_l37 = t308;
                                uint64_t t309 = gm_l2;
                                void * t310 = gm_l0;
                                void * t311 = gm_l37;
                                gm_f_stack_expr_33aekgt_sso7d0d((void *)&gm_l77, (void *)NULL, cx, NULL, t310, t311);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t312 = (uint8_t)!((((uint8_t *)&gm_l77))[0] != 0);
                                if (t312) {
                                } else {
                                    gm_tgeh6n0c7c8kb t313 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l77) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                    GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t313);
                                    goto gm_fdone;
                                }
                                uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l77) + 8));
                                uint64_t t315 = (t309 > t314 ? t309 : t314);
                                gm_l2 = t315;
                                gm_b16_8 t316 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                gm_l38 = t316;
                                gm_l39 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t317 = gm_l39;
                                        uint64_t t318 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                        uint8_t t319 = (t317 < t318);
                                        if (!t319) {
                                            goto gm_lb39;
                                        }
                                        {
                                            void * t320 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                            uint64_t t321 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                            uint64_t t322 = gm_l39;
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l40), (((uint8_t *)t320) + (uintptr_t)t322 * 40), 40);
                                                    void * t323 = gm_l0;
                                                    void * t324 = GM_LD(void *, ((uint8_t *)t323));
                                                    void * t325 = GM_LD(void *, (((uint8_t *)t324) + 1160));
                                                    uint64_t t326 = GM_LD(uint64_t, ((((uint8_t *)t324) + 1160) + 8));
                                                    uint32_t t327 = GM_LD(uint32_t, ((uint8_t *)&F.l40));
                                                    if ((uintptr_t)t327 >= (uintptr_t)(t326)) gm_trap_index((uintptr_t)t327, t326, gm_src4tam33qo20j7, 226, 28);
                                                    gm_b16_8 t328 = GM_LD(gm_b16_8, ((((uint8_t *)t325) + (uintptr_t)t327 * 56) + 40));
                                                    gm_l41 = t328;
                                                    gm_b16_8 t329 = GM_LD(gm_b16_8, (((uint8_t *)&F.l40) + 24));
                                                    gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&t329));
                                                    gm_l42 = t330;
                                                    gm_l43 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t331 = gm_l43;
                                                            uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                            uint8_t t333 = (t331 < t332);
                                                            if (!t333) {
                                                                goto gm_lb44;
                                                            }
                                                            {
                                                                uint64_t t334 = gm_l43;
                                                                void * t335 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                                                uint64_t t336 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                uint64_t t337 = gm_l43;
                                                                uint32_t t338 = GM_LD(uint32_t, (((uint8_t *)t335) + (uintptr_t)t337 * 4));
                                                                gm_tn68el8d14vku t339;
                                                                GM_ST(uint32_t, (uint8_t *)&t339 + 12, 0);
                                                                GM_ST(uint64_t, ((uint8_t *)&t339 + 0), t334);
                                                                GM_ST(uint32_t, ((uint8_t *)&t339 + 8), t338);
                                                                gm_l78 = t339;
                                                                {
                                                                    {
                                                                        uint64_t t340 = GM_LD(uint64_t, ((uint8_t *)&gm_l78));
                                                                        gm_l44 = t340;
                                                                        uint32_t t341 = GM_LD(uint32_t, (((uint8_t *)&gm_l78) + 8));
                                                                        gm_l45 = t341;
                                                                        {
                                                                            {
                                                                                uint64_t t342 = gm_l44;
                                                                                uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                                                uint8_t t344 = (t342 < t343);
                                                                                if (!t344) {
                                                                                    goto gm_lb50;
                                                                                }
                                                                                void * t345 = GM_LD(void *, ((uint8_t *)&gm_l41));
                                                                                uint64_t t346 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                                                uint64_t t347 = gm_l44;
                                                                                gm_t9qkh0rsooc8d t348 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t345) + (uintptr_t)t347 * 56) + 16));
                                                                                uint8_t t349 = GM_LD(uint8_t, (((uint8_t *)&t348) + 0));
                                                                                uint8_t t350 = (uint8_t)((t349 == ((uint8_t)2ULL)));
                                                                                if (!t350) {
                                                                                    goto gm_lb50;
                                                                                }
                                                                                uint64_t t351 = gm_l2;
                                                                                void * t352 = gm_l0;
                                                                                uint32_t t353 = gm_l45;
                                                                                gm_t9qkh0rsooc8d t354;
                                                                                GM_ST(uint8_t, ((uint8_t *)&t354 + 0), ((uint8_t)2ULL));
                                                                                gm_b16_8 t355 = gm_f_empty_slice_g3tddrb_2();
                                                                                gm_b16_8 t356 = GM_LD(gm_b16_8, ((uint8_t *)&t355));
                                                                                void * t357 = gm_l0;
                                                                                gm_b16_8 t358 = GM_LD(gm_b16_8, (((uint8_t *)t357) + 48));
                                                                                gm_b16_8 t359 = GM_LD(gm_b16_8, ((uint8_t *)&t358));
                                                                                void * t360 = gm_l1;
                                                                                gm_tl874t2atnlh3 t361 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t360) + 72));
                                                                                gm_f_stack_call_poqmlno_sso7d0d((void *)&gm_l79, (void *)NULL, cx, NULL, t352, t353, t356, t359, t361);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                uint8_t t362 = (uint8_t)!((((uint8_t *)&gm_l79))[0] != 0);
                                                                                if (t362) {
                                                                                } else {
                                                                                    gm_tgeh6n0c7c8kb t363 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l79) + 8));
                                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                                                                    ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                                                                    GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t363);
                                                                                    goto gm_fdone;
                                                                                }
                                                                                uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&gm_l79) + 8));
                                                                                uint64_t t365 = (t351 > t364 ? t351 : t364);
                                                                                gm_l2 = t365;
                                                                                goto gm_lb49;
                                                                            }
gm_lb50:;
                                                                        }
gm_lb49:;
                                                                        goto gm_lb47;
                                                                    }
gm_lb48:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 227, 21);
                                                                }
gm_lb47:;
                                                            }
gm_lb46:;
                                                            uint64_t t366 = gm_l43;
                                                            uint64_t t367 = (uint64_t)((uint64_t)t366 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l43 = t367;
                                                        }
                                                    }
gm_lb44:;
                                                    goto gm_lb42;
                                                }
gm_lb43:;
                                                gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 225, 17);
                                            }
gm_lb42:;
                                        }
gm_lb41:;
                                        uint64_t t368 = gm_l39;
                                        uint64_t t369 = (uint64_t)((uint64_t)t368 + (uint64_t)((uint64_t)1ULL));
                                        gm_l39 = t369;
                                    }
                                }
gm_lb39:;
                                goto gm_lb37;
                            }
gm_lb38:;
                            void * t370 = gm_l0;
                            uint64_t t371 = GM_LD(uint64_t, ((((uint8_t *)t370) + 48) + 8));
                            gm_l46 = t371;
                            void * t372 = gm_l0;
                            void * t373 = (void *)(((uint8_t *)t372) + 48);
                            gm_b16_8 t374 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                            gm_b16_8 t375 = GM_LD(gm_b16_8, ((uint8_t *)&t374));
                            gm_b0_1 t376 = gm_f_extend_2kurgou_sso7d0d((void *)NULL, cx, NULL, t373, t375);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t377 = gm_l0;
                            void * t378 = GM_LD(void *, (((uint8_t *)&F.l23) + 32));
                            gm_f_stack_expr_33aekgt_sso7d0d((void *)&F.l47, (void *)NULL, cx, NULL, t377, t378);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t379 = gm_l0;
                            void * t380 = (void *)(((uint8_t *)t379) + 48);
                            uint64_t t381 = gm_l46;
                            gm_f_truncate_31h1fac(t380, t381);
                            uint64_t t382 = gm_l2;
                            uint8_t t383 = (uint8_t)!((((uint8_t *)&F.l47))[0] != 0);
                            if (t383) {
                            } else {
                                gm_tgeh6n0c7c8kb t384 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&F.l47) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t384);
                                goto gm_fdone;
                            }
                            uint64_t t385 = GM_LD(uint64_t, (((uint8_t *)&F.l47) + 8));
                            uint64_t t386 = (t382 > t385 ? t382 : t385);
                            gm_l2 = t386;
                        }
gm_lb37:;
                    }
                    {
                        goto gm_lb1;
                    }
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t387 = GM_LD(uint8_t, ((((uint8_t *)t80) + 8) + 0));
                    uint8_t t388 = (uint8_t)(t387 == ((uint8_t)47ULL));
                    if (!t388) {
                        goto gm_lb51;
                    }
                    void * t389 = GM_LD(void *, ((((uint8_t *)t80) + 8) + 8));
                    gm_l48 = t389;
                    void * t390 = gm_l0;
                    void * t391 = GM_LD(void *, (((uint8_t *)t390) + 8));
                    uint64_t t392 = GM_LD(uint64_t, ((((uint8_t *)t390) + 8) + 8));
                    uint64_t t393 = (uint64_t)((uint64_t)t392 - (uint64_t)((uint64_t)1ULL));
                    uint8_t t394 = (t393 < t392);
                    if (t394) {
                        gm_tha5675rv512q t395 = GM_LD(gm_tha5675rv512q, (((uint8_t *)t391) + (uintptr_t)t393 * 48));
                        GM_ST(uint8_t, (uint8_t *)&gm_l80 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l80 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l80 + 52, 0);
                        GM_ST(gm_tha5675rv512q, ((uint8_t *)&gm_l80), t395);
                        ((uint8_t *)&gm_l80)[48] = 1;
                    } else {
                        memset(&gm_l80, 0, sizeof gm_l80);
                    }
                    {
                        memmove(((uint8_t *)&gm_l81), ((uint8_t *)&gm_l80), 56);
                    }
                    uint8_t t396 = (uint8_t)((((uint8_t *)&gm_l81))[48] != 0);
                    if (t396) {
                        memmove(((uint8_t *)&F.l49), ((uint8_t *)&gm_l81), 48);
                    } else {
                        gm_tgeh6n0c7c8kb t397;
                        memset(&t397, 0, sizeof t397);
                        GM_ST(uint8_t, ((uint8_t *)&t397 + 0), ((uint8_t)0ULL));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                        GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t397);
                        goto gm_fdone;
                    }
                    {
                        void * t398 = gm_l0;
                        void * t399 = GM_LD(void *, ((uint8_t *)t398));
                        uint32_t t400 = GM_LD(uint32_t, ((uint8_t *)&F.l49));
                        gm_f_def_of_m512sbu((void *)&F.l50, t399, t400);
                    }
                    void * t401 = gm_l48;
                    gm_b16_8 t402 = GM_LD(gm_b16_8, ((uint8_t *)t401));
                    gm_l51 = t402;
                    gm_l52 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t403 = gm_l52;
                            uint64_t t404 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                            uint8_t t405 = (t403 < t404);
                            if (!t405) {
                                goto gm_lb52;
                            }
                            {
                                void * t406 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                uint64_t t407 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                uint64_t t408 = gm_l52;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l53), (((uint8_t *)t406) + (uintptr_t)t408 * 32), 32);
                                        {
                                            {
                                                uint8_t t409 = GM_LD(uint8_t, (((uint8_t *)&gm_l53) + 0));
                                                uint8_t t410 = (uint8_t)(t409 == ((uint8_t)0ULL));
                                                if (!t410) {
                                                    goto gm_lb58;
                                                }
                                                uint32_t t411 = GM_LD(uint32_t, (((uint8_t *)&gm_l53) + 8));
                                                gm_l54 = t411;
                                                uint8_t t412 = (uint8_t)(GM_LD(void *, ((((uint8_t *)&gm_l53) + 8) + 8)) != 0);
                                                if (!t412) {
                                                    goto gm_lb58;
                                                }
                                                void * t413 = GM_LD(void *, ((((uint8_t *)&gm_l53) + 8) + 8));
                                                gm_l55 = t413;
                                                void * t414 = GM_LD(void *, (((uint8_t *)&F.l50) + 24));
                                                uint64_t t415 = GM_LD(uint64_t, ((((uint8_t *)&F.l50) + 24) + 8));
                                                uint32_t t416 = gm_l54;
                                                if ((uintptr_t)t416 >= (uintptr_t)(t415)) gm_trap_index((uintptr_t)t416, t415, gm_src4tam33qo20j7, 246, 28);
                                                uint8_t t417 = GM_LD(uint8_t, ((((uint8_t *)t414) + (uintptr_t)t416 * 40) + 20));
                                                uint8_t t418 = (uint8_t)!t417;
                                                if (t418) {
                                                    {
                                                        {
                                                            void * t419 = gm_l0;
                                                            void * t420 = gm_l55;
                                                            gm_t9805qtonbsag t421 = gm_f_stack_target_7vr78v6(t419, t420);
                                                            gm_l82 = t421;
                                                            uint8_t t422 = (uint8_t)((((uint8_t *)&gm_l82))[4] != 0);
                                                            if (!t422) {
                                                                goto gm_lb60;
                                                            }
                                                            uint32_t t423 = GM_LD(uint32_t, ((uint8_t *)&gm_l82));
                                                            gm_l56 = t423;
                                                            void * t424 = gm_l0;
                                                            void * t425 = GM_LD(void *, (((uint8_t *)t424) + 8));
                                                            uint64_t t426 = GM_LD(uint64_t, ((((uint8_t *)t424) + 8) + 8));
                                                            void * t427 = gm_l0;
                                                            uint64_t t428 = GM_LD(uint64_t, ((((uint8_t *)t427) + 8) + 8));
                                                            uint64_t x431 = t428;
                                                            uint64_t r429 = (uint64_t)(x431 - ((uint64_t)1ULL)); bool o430 = r429 > x431;
                                                            if (o430) gm_trap("integer overflow in `-`", gm_src4tam33qo20j7, 248, 45);
                                                            uint64_t t432 = r429;
                                                            if ((uintptr_t)t432 >= (uintptr_t)(t426)) gm_trap_index((uintptr_t)t432, t426, gm_src4tam33qo20j7, 248, 38);
                                                            void * t433 = (void *)((((uint8_t *)t425) + (uintptr_t)t432 * 48) + 8);
                                                            uint32_t t434 = gm_l54;
                                                            uint32_t t435 = gm_l56;
                                                            gm_b0_1 t436 = gm_f_bind_fn_pefln9r_sso7d0d((void *)NULL, cx, NULL, t433, t434, t435);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb59;
                                                        }
gm_lb60:;
                                                    }
gm_lb59:;
                                                }
                                                goto gm_lb57;
                                            }
gm_lb58:;
                                        }
gm_lb57:;
                                        goto gm_lb55;
                                    }
gm_lb56:;
                                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 244, 13);
                                }
gm_lb55:;
                            }
gm_lb54:;
                            uint64_t t437 = gm_l52;
                            uint64_t t438 = (uint64_t)((uint64_t)t437 + (uint64_t)((uint64_t)1ULL));
                            gm_l52 = t438;
                        }
                    }
gm_lb52:;
                    void * t439 = gm_l1;
                    gm_b16_8 t440 = gm_f_stack_children_dedraea_sso7d0d((void *)NULL, cx, NULL, t439);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l57 = t440;
                    gm_l58 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t441 = gm_l58;
                            uint64_t t442 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                            uint8_t t443 = (t441 < t442);
                            if (!t443) {
                                goto gm_lb61;
                            }
                            {
                                void * t444 = GM_LD(void *, ((uint8_t *)&gm_l57));
                                uint64_t t445 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                                uint64_t t446 = gm_l58;
                                {
                                    {
                                        void * t447 = GM_LD(void *, (((uint8_t *)t444) + (uintptr_t)t446 * 8));
                                        gm_l59 = t447;
                                        uint64_t t448 = gm_l2;
                                        void * t449 = gm_l0;
                                        void * t450 = gm_l59;
                                        gm_f_stack_expr_33aekgt_sso7d0d((void *)&gm_l83, (void *)NULL, cx, NULL, t449, t450);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t451 = (uint8_t)!((((uint8_t *)&gm_l83))[0] != 0);
                                        if (t451) {
                                        } else {
                                            gm_tgeh6n0c7c8kb t452 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l83) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t452);
                                            goto gm_fdone;
                                        }
                                        uint64_t t453 = GM_LD(uint64_t, (((uint8_t *)&gm_l83) + 8));
                                        uint64_t t454 = (t448 > t453 ? t448 : t453);
                                        gm_l2 = t454;
                                        goto gm_lb64;
                                    }
gm_lb65:;
                                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 253, 13);
                                }
gm_lb64:;
                            }
gm_lb63:;
                            uint64_t t455 = gm_l58;
                            uint64_t t456 = (uint64_t)((uint64_t)t455 + (uint64_t)((uint64_t)1ULL));
                            gm_l58 = t456;
                        }
                    }
gm_lb61:;
                    goto gm_lb1;
                }
gm_lb51:;
            }
            {
                {
                    void * t457 = gm_l1;
                    gm_b16_8 t458 = gm_f_stack_children_dedraea_sso7d0d((void *)NULL, cx, NULL, t457);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l60 = t458;
                    gm_l61 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t459 = gm_l61;
                            uint64_t t460 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                            uint8_t t461 = (t459 < t460);
                            if (!t461) {
                                goto gm_lb67;
                            }
                            {
                                void * t462 = GM_LD(void *, ((uint8_t *)&gm_l60));
                                uint64_t t463 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                                uint64_t t464 = gm_l61;
                                {
                                    {
                                        void * t465 = GM_LD(void *, (((uint8_t *)t462) + (uintptr_t)t464 * 8));
                                        gm_l62 = t465;
                                        uint64_t t466 = gm_l2;
                                        void * t467 = gm_l0;
                                        void * t468 = gm_l62;
                                        gm_f_stack_expr_33aekgt_sso7d0d((void *)&gm_l84, (void *)NULL, cx, NULL, t467, t468);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t469 = (uint8_t)!((((uint8_t *)&gm_l84))[0] != 0);
                                        if (t469) {
                                        } else {
                                            gm_tgeh6n0c7c8kb t470 = GM_LD(gm_tgeh6n0c7c8kb, (((uint8_t *)&gm_l84) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                                            GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t470);
                                            goto gm_fdone;
                                        }
                                        uint64_t t471 = GM_LD(uint64_t, (((uint8_t *)&gm_l84) + 8));
                                        uint64_t t472 = (t466 > t471 ? t466 : t471);
                                        gm_l2 = t472;
                                        goto gm_lb70;
                                    }
gm_lb71:;
                                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 256, 13);
                                }
gm_lb70:;
                            }
gm_lb69:;
                            uint64_t t473 = gm_l61;
                            uint64_t t474 = (uint64_t)((uint64_t)t473 + (uint64_t)((uint64_t)1ULL));
                            gm_l61 = t474;
                        }
                    }
gm_lb67:;
                    goto gm_lb1;
                }
gm_lb66:;
                gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 170, 5);
            }
        }
gm_lb1:;
    }
    {
        uint64_t t475 = gm_l2;
        memset(&(*(gm_toabfckqu3onu *)gm_out), 0, sizeof (*(gm_toabfckqu3onu *)gm_out));
        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 0;
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t475);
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
inline __attribute__((aligned(4))) uint64_t gm_f_stack_frame_68512ca(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_stack_frame_68512ca F;
    void * gm_l0; /* a */
    uint32_t gm_l1; /* g */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tb31k5l794t7p gm_l4; /* c */
    uint64_t gm_l6; /* c */
    GM_STACK_CHECK(&F, 326u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t7) + 128));
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                {
                    {
                        gm_tb31k5l794t7p t15 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t12) + (uintptr_t)t14 * 16));
                        gm_l4 = t15;
                        uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
                        uint32_t t17 = gm_l1;
                        uint8_t t18 = ((t16 == t17));
                        if (t18) {
                            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            F.ret = t19;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 126, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l3;
            uint64_t t21 = (uint64_t)((uint64_t)t20 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t21;
        }
    }
gm_lb1:;
    void * t22 = gm_l0;
    void * t23 = GM_LD(void *, ((uint8_t *)t22));
    uint32_t t24 = gm_l1;
    gm_f_def_of_m512sbu((void *)&F.l5, t23, t24);
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, ((uint8_t *)t25));
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 24));
    gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
    void * t29 = GM_LD(void *, (((uint8_t *)&F.l5) + 40));
    uint64_t t30 = gm_f_frame_cost_oei64tv((void *)NULL, cx, NULL, t26, t28, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t30;
    void * t31 = gm_l0;
    void * t32 = (void *)(((uint8_t *)t31) + 128);
    uint32_t t33 = gm_l1;
    uint64_t t34 = gm_l6;
    gm_tb31k5l794t7p t35;
    GM_ST(uint32_t, (uint8_t *)&t35 + 4, 0);
    GM_ST(uint32_t, ((uint8_t *)&t35 + 0), t33);
    GM_ST(uint64_t, ((uint8_t *)&t35 + 8), t34);
    gm_b0_1 t36 = gm_f_push_1mcf4ec((void *)NULL, cx, NULL, t32, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t37 = gm_l6;
    F.ret = t37;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_stack_frame_68512ca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_stack_frame_68512ca F;
    void * gm_l0; /* a */
    uint32_t gm_l1; /* g */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tb31k5l794t7p gm_l4; /* c */
    uint64_t gm_l6; /* c */
    GM_STACK_CHECK(&F, 326u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t7) + 128));
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                {
                    {
                        gm_tb31k5l794t7p t15 = GM_LD(gm_tb31k5l794t7p, (((uint8_t *)t12) + (uintptr_t)t14 * 16));
                        gm_l4 = t15;
                        uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
                        uint32_t t17 = gm_l1;
                        uint8_t t18 = ((t16 == t17));
                        if (t18) {
                            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            F.ret = t19;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 126, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l3;
            uint64_t t21 = (uint64_t)((uint64_t)t20 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t21;
        }
    }
gm_lb1:;
    void * t22 = gm_l0;
    void * t23 = GM_LD(void *, ((uint8_t *)t22));
    uint32_t t24 = gm_l1;
    gm_f_def_of_m512sbu((void *)&F.l5, t23, t24);
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, ((uint8_t *)t25));
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 24));
    gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
    void * t29 = GM_LD(void *, (((uint8_t *)&F.l5) + 40));
    uint64_t t30 = gm_f_frame_cost_oei64tv_sso7d0d((void *)NULL, cx, NULL, t26, t28, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t30;
    void * t31 = gm_l0;
    void * t32 = (void *)(((uint8_t *)t31) + 128);
    uint32_t t33 = gm_l1;
    uint64_t t34 = gm_l6;
    gm_tb31k5l794t7p t35;
    GM_ST(uint32_t, (uint8_t *)&t35 + 4, 0);
    GM_ST(uint32_t, ((uint8_t *)&t35 + 0), t33);
    GM_ST(uint64_t, ((uint8_t *)&t35 + 8), t34);
    gm_b0_1 t36 = gm_f_push_1mcf4ec_sso7d0d((void *)NULL, cx, NULL, t32, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t37 = gm_l6;
    F.ret = t37;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_stack_perform_soivemm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_stack_perform_soivemm F;
    void * gm_l0; /* a */
    void * gm_l1; /* eref */
    uint32_t gm_l2; /* op */
    gm_b16_8 gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l5; /* ops */
    gm_b16_8 gm_l6; /* unknown */
    uint64_t gm_l7; /* k */
    GM_STACK_CHECK(&F, 800u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 1160));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 1160) + 8));
    void * t11 = gm_l1;
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)t11));
    if ((uintptr_t)t12 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t12, t10, gm_src4tam33qo20j7, 281, 12);
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((((uint8_t *)t9) + (uintptr_t)t12 * 56) + 40));
    gm_l5 = t13;
    {
        {
            uint32_t t14 = gm_l2;
            uint64_t t15 = (uint64_t)t14;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint32_t t20 = gm_l2;
            if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_src4tam33qo20j7, 283, 32);
            gm_t9qkh0rsooc8d t21 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t18) + (uintptr_t)t20 * 56) + 16));
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&t21) + 0));
            uint8_t t23 = (uint8_t)((t22 == ((uint8_t)2ULL)));
            if (!t23) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t24;
            GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)2ULL));
            memset(&(*(gm_toabfckqu3onu *)gm_out), 0, sizeof (*(gm_toabfckqu3onu *)gm_out));
            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 0;
            GM_ST(uint64_t, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), ((uint64_t)0ULL));
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, ((uint8_t *)t25));
    void * t27 = (void *)(((uint8_t *)t26) + 8);
    void * t28 = gm_l1;
    gm_b16_8 t29 = gm_f_show_ref_aqt1t7c((void *)NULL, cx, NULL, t27, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t30;
    GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t29);
    gm_b16_8 t31 = gm_f_format_845n386((void *)NULL, cx, NULL, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t31;
    void * t32 = gm_l0;
    uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t32) + 48) + 8));
    gm_l7 = t33;
    {
        for (;;) {
            uint64_t t34 = gm_l7;
            uint8_t t35 = (t34 > ((uint64_t)0ULL));
            if (!t35) {
                goto gm_lb3;
            }
            {
                uint64_t t36 = gm_l7;
                uint64_t x39 = t36;
                uint64_t r37 = (uint64_t)(x39 - ((uint64_t)1ULL)); bool o38 = r37 > x39;
                if (o38) gm_trap("integer overflow in `-`", gm_src4tam33qo20j7, 287, 9);
                uint64_t t40 = r37;
                gm_l7 = t40;
                void * t41 = gm_l0;
                void * t42 = GM_LD(void *, (((uint8_t *)t41) + 48));
                uint64_t t43 = GM_LD(uint64_t, ((((uint8_t *)t41) + 48) + 8));
                uint64_t t44 = gm_l7;
                if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_src4tam33qo20j7, 288, 27);
                void * t45 = (void *)(((uint8_t *)t42) + (uintptr_t)t44 * 40);
                void * t46 = gm_l1;
                int32_t t47 = gm_f_cmp_ref_8ntrqll(t45, t46);
                uint8_t t48 = (!(t47 == ((int32_t)0LL)));
                if (t48) {
                    goto gm_lb5;
                }
                {
                    void * t49 = gm_l0;
                    void * t50 = GM_LD(void *, (((uint8_t *)t49) + 48));
                    uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 48) + 8));
                    uint64_t t52 = gm_l7;
                    if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_src4tam33qo20j7, 289, 14);
                    memmove(((uint8_t *)&F.l8), (((uint8_t *)t50) + (uintptr_t)t52 * 40), 40);
                }
                uint32_t t53 = gm_l2;
                uint64_t t54 = (uint64_t)t53;
                uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)&F.l8) + 24) + 8));
                uint8_t t56 = (t54 >= t55);
                if (t56) {
                    gm_tl874t2atnlh3 t57 = gm_l4;
                    gm_b16_8 t58 = gm_l6;
                    gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
                    gm_tbgd14esf0jvi t60;
                    GM_ST(uint32_t, (uint8_t *)&t60 + 12, 0);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t60 + 0), t57);
                    GM_ST(gm_b16_8, ((uint8_t *)&t60 + 16), t59);
                    gm_tgeh6n0c7c8kb t61;
                    GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t61 + 8), t60);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                    GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t61);
                    goto gm_fdone;
                }
                {
                    void * t62 = gm_l0;
                    void * t63 = GM_LD(void *, (((uint8_t *)&F.l8) + 24));
                    uint64_t t64 = GM_LD(uint64_t, ((((uint8_t *)&F.l8) + 24) + 8));
                    uint32_t t65 = gm_l2;
                    if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_src4tam33qo20j7, 291, 30);
                    uint32_t t66 = GM_LD(uint32_t, (((uint8_t *)t63) + (uintptr_t)t65 * 4));
                    gm_b16_8 t67 = gm_l3;
                    void * t68 = gm_l0;
                    void * t69 = GM_LD(void *, (((uint8_t *)t68) + 48));
                    uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 48) + 8));
                    uint64_t t71 = gm_l7;
                    uint64_t t72 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t73 = (uintptr_t)t71;
                    if (t72 > t73 || t73 > (uintptr_t)t70) gm_trap_slice(t72, t73, t70, gm_src4tam33qo20j7, 291, 51);
                    uint64_t t74 = ((uintptr_t)t71) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t75;
                    GM_ST(void *, (uint8_t *)&t75, (void *)(((uint8_t *)t69 + (uintptr_t)((uint64_t)0ULL) * 40)));
                    GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(t74));
                    gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                    gm_tl874t2atnlh3 t77 = gm_l4;
                    gm_f_stack_call_poqmlno((void *)&(*(gm_toabfckqu3onu *)gm_out), (void *)NULL, cx, NULL, t62, t66, t67, t76, t77);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    {
        gm_tl874t2atnlh3 t78 = gm_l4;
        gm_b16_8 t79 = gm_l6;
        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
        gm_tbgd14esf0jvi t81;
        GM_ST(uint32_t, (uint8_t *)&t81 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t81 + 0), t78);
        GM_ST(gm_b16_8, ((uint8_t *)&t81 + 16), t80);
        gm_tgeh6n0c7c8kb t82;
        GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t82 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t82 + 8), t81);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
        GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t82);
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
__attribute__((aligned(4))) void gm_f_stack_perform_soivemm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_stack_perform_soivemm F;
    void * gm_l0; /* a */
    void * gm_l1; /* eref */
    uint32_t gm_l2; /* op */
    gm_b16_8 gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l5; /* ops */
    gm_b16_8 gm_l6; /* unknown */
    uint64_t gm_l7; /* k */
    GM_STACK_CHECK(&F, 800u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 1160));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 1160) + 8));
    void * t11 = gm_l1;
    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)t11));
    if ((uintptr_t)t12 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t12, t10, gm_src4tam33qo20j7, 281, 12);
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((((uint8_t *)t9) + (uintptr_t)t12 * 56) + 40));
    gm_l5 = t13;
    {
        {
            uint32_t t14 = gm_l2;
            uint64_t t15 = (uint64_t)t14;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint32_t t20 = gm_l2;
            if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_src4tam33qo20j7, 283, 32);
            gm_t9qkh0rsooc8d t21 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t18) + (uintptr_t)t20 * 56) + 16));
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&t21) + 0));
            uint8_t t23 = (uint8_t)((t22 == ((uint8_t)2ULL)));
            if (!t23) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t24;
            GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)2ULL));
            memset(&(*(gm_toabfckqu3onu *)gm_out), 0, sizeof (*(gm_toabfckqu3onu *)gm_out));
            ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 0;
            GM_ST(uint64_t, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), ((uint64_t)0ULL));
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, ((uint8_t *)t25));
    void * t27 = (void *)(((uint8_t *)t26) + 8);
    void * t28 = gm_l1;
    gm_b16_8 t29 = gm_f_show_ref_aqt1t7c_sso7d0d((void *)NULL, cx, NULL, t27, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t30;
    GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t29);
    gm_b16_8 t31 = gm_f_format_845n386_sso7d0d((void *)NULL, cx, NULL, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t31;
    void * t32 = gm_l0;
    uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t32) + 48) + 8));
    gm_l7 = t33;
    {
        for (;;) {
            uint64_t t34 = gm_l7;
            uint8_t t35 = (t34 > ((uint64_t)0ULL));
            if (!t35) {
                goto gm_lb3;
            }
            {
                uint64_t t36 = gm_l7;
                uint64_t x39 = t36;
                uint64_t r37 = (uint64_t)(x39 - ((uint64_t)1ULL)); bool o38 = r37 > x39;
                if (o38) gm_trap("integer overflow in `-`", gm_src4tam33qo20j7, 287, 9);
                uint64_t t40 = r37;
                gm_l7 = t40;
                void * t41 = gm_l0;
                void * t42 = GM_LD(void *, (((uint8_t *)t41) + 48));
                uint64_t t43 = GM_LD(uint64_t, ((((uint8_t *)t41) + 48) + 8));
                uint64_t t44 = gm_l7;
                if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_src4tam33qo20j7, 288, 27);
                void * t45 = (void *)(((uint8_t *)t42) + (uintptr_t)t44 * 40);
                void * t46 = gm_l1;
                int32_t t47 = gm_f_cmp_ref_8ntrqll(t45, t46);
                uint8_t t48 = (!(t47 == ((int32_t)0LL)));
                if (t48) {
                    goto gm_lb5;
                }
                {
                    void * t49 = gm_l0;
                    void * t50 = GM_LD(void *, (((uint8_t *)t49) + 48));
                    uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 48) + 8));
                    uint64_t t52 = gm_l7;
                    if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_src4tam33qo20j7, 289, 14);
                    memmove(((uint8_t *)&F.l8), (((uint8_t *)t50) + (uintptr_t)t52 * 40), 40);
                }
                uint32_t t53 = gm_l2;
                uint64_t t54 = (uint64_t)t53;
                uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)&F.l8) + 24) + 8));
                uint8_t t56 = (t54 >= t55);
                if (t56) {
                    gm_tl874t2atnlh3 t57 = gm_l4;
                    gm_b16_8 t58 = gm_l6;
                    gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
                    gm_tbgd14esf0jvi t60;
                    GM_ST(uint32_t, (uint8_t *)&t60 + 12, 0);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t60 + 0), t57);
                    GM_ST(gm_b16_8, ((uint8_t *)&t60 + 16), t59);
                    gm_tgeh6n0c7c8kb t61;
                    GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t61 + 8), t60);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
                    GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t61);
                    goto gm_fdone;
                }
                {
                    void * t62 = gm_l0;
                    void * t63 = GM_LD(void *, (((uint8_t *)&F.l8) + 24));
                    uint64_t t64 = GM_LD(uint64_t, ((((uint8_t *)&F.l8) + 24) + 8));
                    uint32_t t65 = gm_l2;
                    if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_src4tam33qo20j7, 291, 30);
                    uint32_t t66 = GM_LD(uint32_t, (((uint8_t *)t63) + (uintptr_t)t65 * 4));
                    gm_b16_8 t67 = gm_l3;
                    void * t68 = gm_l0;
                    void * t69 = GM_LD(void *, (((uint8_t *)t68) + 48));
                    uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 48) + 8));
                    uint64_t t71 = gm_l7;
                    uint64_t t72 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t73 = (uintptr_t)t71;
                    if (t72 > t73 || t73 > (uintptr_t)t70) gm_trap_slice(t72, t73, t70, gm_src4tam33qo20j7, 291, 51);
                    uint64_t t74 = ((uintptr_t)t71) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t75;
                    GM_ST(void *, (uint8_t *)&t75, (void *)(((uint8_t *)t69 + (uintptr_t)((uint64_t)0ULL) * 40)));
                    GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(t74));
                    gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                    gm_tl874t2atnlh3 t77 = gm_l4;
                    gm_f_stack_call_poqmlno_sso7d0d((void *)&(*(gm_toabfckqu3onu *)gm_out), (void *)NULL, cx, NULL, t62, t66, t67, t76, t77);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    {
        gm_tl874t2atnlh3 t78 = gm_l4;
        gm_b16_8 t79 = gm_l6;
        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
        gm_tbgd14esf0jvi t81;
        GM_ST(uint32_t, (uint8_t *)&t81 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t81 + 0), t78);
        GM_ST(gm_b16_8, ((uint8_t *)&t81 + 16), t80);
        gm_tgeh6n0c7c8kb t82;
        GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t82 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&t82 + 8), t81);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out))[0] = 1;
        GM_ST(gm_tgeh6n0c7c8kb, ((uint8_t *)&(*(gm_toabfckqu3onu *)gm_out) + 8), t82);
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
inline __attribute__((aligned(4))) void gm_f_stack_push_expr_bdl56rb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, void * a3) {
    struct gm_fr_stack_push_expr_bdl56rb F;
    void * gm_l0; /* a */
    uint32_t gm_l1; /* g */
    void * gm_l3; /* body */
    GM_STACK_CHECK(&F, 219u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    uint8_t gm_l5;
    {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 8);
        uint32_t t7 = gm_l1;
        gm_trqfvmjtt4sij t8 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_tha5675rv512q t9;
        GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t9 + 0), t7);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t9 + 8), t8);
        gm_b0_1 t10 = gm_f_push_9gqhmau((void *)NULL, cx, NULL, t6, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t11 = gm_l0;
        void * t12 = gm_l3;
        gm_f_stack_expr_33aekgt((void *)&F.l4, (void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t13 = (uint8_t)!((((uint8_t *)&F.l4))[0] != 0);
            if (t13) {
                goto gm_lb2;
            }
            gm_l5 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l5 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 120, 8);
    }
gm_lb1:;
    uint8_t t14 = gm_l5;
    if (t14) {
        void * t15 = gm_l0;
        void * t16 = (void *)(((uint8_t *)t15) + 8);
        gm_tijr008e33o2m t17;
        gm_f_pop_d7svgs5((void *)&t17, t16);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l4), 48);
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
inline __attribute__((aligned(4))) void gm_f_stack_push_expr_bdl56rb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, void * a3) {
    struct gm_fr_stack_push_expr_bdl56rb F;
    void * gm_l0; /* a */
    uint32_t gm_l1; /* g */
    void * gm_l3; /* body */
    GM_STACK_CHECK(&F, 219u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    uint8_t gm_l5;
    {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 8);
        uint32_t t7 = gm_l1;
        gm_trqfvmjtt4sij t8 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_tha5675rv512q t9;
        GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t9 + 0), t7);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t9 + 8), t8);
        gm_b0_1 t10 = gm_f_push_9gqhmau_sso7d0d((void *)NULL, cx, NULL, t6, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t11 = gm_l0;
        void * t12 = gm_l3;
        gm_f_stack_expr_33aekgt_sso7d0d((void *)&F.l4, (void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t13 = (uint8_t)!((((uint8_t *)&F.l4))[0] != 0);
            if (t13) {
                goto gm_lb2;
            }
            gm_l5 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l5 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 120, 8);
    }
gm_lb1:;
    uint8_t t14 = gm_l5;
    if (t14) {
        void * t15 = gm_l0;
        void * t16 = (void *)(((uint8_t *)t15) + 8);
        gm_tijr008e33o2m t17;
        gm_f_pop_d7svgs5((void *)&t17, t16);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l4), 48);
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
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_stack_size_0gijrqq(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_stack_size_0gijrqq F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_tl874t2atnlh3 gm_l5; /* at */
    gm_b16_8 gm_l6; /* why */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l11; /* name */
    uint64_t gm_l13; /* frames */
    GM_STACK_CHECK(&F, 1433u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l14;
    {
        void * t11 = gm_l0;
        gm_trqfvmjtt4sij t12;
        gm_f_list_pe70gj7((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t13;
        gm_f_list_o00nc4s((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t14;
        gm_f_list_msjtuv4((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t15;
        gm_f_list_msjtuv4((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tb8ondtf8obk4 t16;
        GM_ST(void *, ((uint8_t *)&t16 + 0), t11);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t16 + 8), t12);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t16 + 48), t13);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t16 + 88), t14);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t16 + 128), t15);
        F.l3 = t16;
    }
    {
        void * t17 = (void *)((uint8_t *)&F.l3);
        uint32_t t18 = gm_l1;
        gm_b16_8 t19 = gm_f_empty_slice_g3tddrb_2();
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
        gm_b16_8 t21 = gm_f_empty_slice_vndn3a4();
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
        gm_tl874t2atnlh3 t23 = gm_l2;
        gm_f_stack_call_poqmlno((void *)&F.l4, (void *)NULL, cx, NULL, t17, t18, t20, t22, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t24 = (uint8_t)!((((uint8_t *)&F.l4))[0] != 0);
            if (t24) {
                goto gm_lb2;
            }
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)0ULL));
            if (!t26) {
                goto gm_lb2;
            }
            gm_tf5srh4mp4b3i t27;
            memset(&t27, 0, sizeof t27);
            gm_l14 = t27;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t28 = (uint8_t)!((((uint8_t *)&F.l4))[0] != 0);
            if (t28) {
                goto gm_lb3;
            }
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)1ULL));
            if (!t30) {
                goto gm_lb3;
            }
            gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l4) + 8) + 8));
            gm_l5 = t31;
            gm_b16_8 t32 = GM_LD(gm_b16_8, (((((uint8_t *)&F.l4) + 8) + 8) + 16));
            gm_l6 = t32;
            {
                gm_trqfvmjtt4sij t33;
                gm_f_list_epvducg((void *)&t33, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t33;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 8));
            gm_l8 = t34;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t35 = gm_l9;
                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t37 = (t35 < t36);
                    if (!t37) {
                        goto gm_lb4;
                    }
                    {
                        void * t38 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t40 = gm_l9;
                        {
                            {
                                memmove(((uint8_t *)&F.l10), (((uint8_t *)t38) + (uintptr_t)t40 * 48), 48);
                                void * t41 = (void *)((uint8_t *)&F.l7);
                                void * t42 = gm_l0;
                                void * t43 = GM_LD(void *, (((uint8_t *)t42) + 456));
                                uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 456) + 8));
                                uint32_t t45 = GM_LD(uint32_t, ((uint8_t *)&F.l10));
                                if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_src4tam33qo20j7, 65, 62);
                                gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)t43) + (uintptr_t)t45 * 200));
                                gm_tnpifv20irnph t47;
                                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t46);
                                gm_b16_8 t48 = gm_f_format_h4jcodi((void *)NULL, cx, NULL, t47);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&t48));
                                gm_b0_1 t50 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t41, t49);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 65, 13);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t51 = gm_l9;
                    uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t52;
                }
            }
gm_lb4:;
            void * t53 = gm_l0;
            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 456));
            uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 456) + 8));
            uint32_t t56 = gm_l1;
            if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_src4tam33qo20j7, 66, 21);
            gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)t54) + (uintptr_t)t56 * 200));
            gm_l11 = t57;
            {
                gm_tl874t2atnlh3 t58 = gm_l5;
                gm_b16_8 t59 = gm_l11;
                gm_b16_8 t60 = gm_l6;
                gm_t6j6smj7qoctu t61;
                GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t59);
                GM_ST(gm_b16_8, ((uint8_t *)&t61 + 16), t60);
                gm_b16_8 t62 = gm_f_format_t68frbc((void *)NULL, cx, NULL, &t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                gm_t4gut2c9fj1kt t64;
                gm_f_error_s6hn871((void *)&t64, (void *)NULL, cx, NULL, t58, t63);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l12 = t64;
            }
            void * t65 = (void *)((uint8_t *)&F.l12);
            gm_tl874t2atnlh3 t66 = gm_l2;
            gm_b16_8 t67;
            GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sdscrog2npict));
            GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(22));
            gm_b0_1 t68 = gm_f_add_label_50fj7vv((void *)NULL, cx, NULL, t65, t66, t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            uint8_t t70 = (t69 > ((uint64_t)1ULL));
            if (t70) {
                void * t71 = (void *)((uint8_t *)&F.l12);
                gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                gm_b16_8 t74;
                GM_ST(void *, (uint8_t *)&t74, (void *)(gm_sdsrtcf8ng48d));
                GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(5));
                gm_b16_8 t75 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t73, t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t76;
                GM_ST(gm_b16_8, ((uint8_t *)&t76 + 0), t75);
                gm_b16_8 t77 = gm_f_format_hp1rthv((void *)NULL, cx, NULL, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
                gm_b0_1 t79 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t71, t78);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t80 = gm_l0;
                gm_b0_1 t81 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t80, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l12)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_tf5srh4mp4b3i t82;
            memset(&t82, 0, sizeof t82);
            gm_l14 = t82;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t83 = (uint8_t)!((((uint8_t *)&F.l4))[0] != 0);
            if (!t83) {
                goto gm_lb9;
            }
            uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
            gm_l13 = t84;
            uint64_t r85; bool o86 = __builtin_add_overflow(((uint64_t)8192ULL), ((uint64_t)1024ULL), &r85);
            if (o86) gm_trap("integer overflow in `+`", gm_src4tam33qo20j7, 73, 22);
            uint64_t t87 = r85;
            uint64_t t88 = gm_l13;
            uint64_t r89; bool o90 = __builtin_add_overflow(t87, t88, &r89);
            uint64_t t91 = o90 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r89;
            uint64_t t92 = (t91 > ((uint64_t)16384ULL) ? t91 : ((uint64_t)16384ULL));
            gm_tf5srh4mp4b3i t93;
            GM_ST(uint8_t, (uint8_t *)&t93 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t93 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t93 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t93), t92);
            ((uint8_t *)&t93)[8] = 1;
            gm_l14 = t93;
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 61, 5);
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t94 = gm_l14;
    F.ret = t94;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_stack_size_0gijrqq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_stack_size_0gijrqq F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_tl874t2atnlh3 gm_l5; /* at */
    gm_b16_8 gm_l6; /* why */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l11; /* name */
    uint64_t gm_l13; /* frames */
    GM_STACK_CHECK(&F, 1433u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l14;
    {
        void * t11 = gm_l0;
        gm_trqfvmjtt4sij t12;
        gm_f_list_pe70gj7_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t13;
        gm_f_list_o00nc4s_sso7d0d((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t14;
        gm_f_list_msjtuv4_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t15;
        gm_f_list_msjtuv4_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tb8ondtf8obk4 t16;
        GM_ST(void *, ((uint8_t *)&t16 + 0), t11);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t16 + 8), t12);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t16 + 48), t13);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t16 + 88), t14);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t16 + 128), t15);
        F.l3 = t16;
    }
    {
        void * t17 = (void *)((uint8_t *)&F.l3);
        uint32_t t18 = gm_l1;
        gm_b16_8 t19 = gm_f_empty_slice_g3tddrb_2();
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
        gm_b16_8 t21 = gm_f_empty_slice_vndn3a4();
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
        gm_tl874t2atnlh3 t23 = gm_l2;
        gm_f_stack_call_poqmlno_sso7d0d((void *)&F.l4, (void *)NULL, cx, NULL, t17, t18, t20, t22, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t24 = (uint8_t)!((((uint8_t *)&F.l4))[0] != 0);
            if (t24) {
                goto gm_lb2;
            }
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)0ULL));
            if (!t26) {
                goto gm_lb2;
            }
            gm_tf5srh4mp4b3i t27;
            memset(&t27, 0, sizeof t27);
            gm_l14 = t27;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t28 = (uint8_t)!((((uint8_t *)&F.l4))[0] != 0);
            if (t28) {
                goto gm_lb3;
            }
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)1ULL));
            if (!t30) {
                goto gm_lb3;
            }
            gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l4) + 8) + 8));
            gm_l5 = t31;
            gm_b16_8 t32 = GM_LD(gm_b16_8, (((((uint8_t *)&F.l4) + 8) + 8) + 16));
            gm_l6 = t32;
            {
                gm_trqfvmjtt4sij t33;
                gm_f_list_epvducg_sso7d0d((void *)&t33, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t33;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 8));
            gm_l8 = t34;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t35 = gm_l9;
                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t37 = (t35 < t36);
                    if (!t37) {
                        goto gm_lb4;
                    }
                    {
                        void * t38 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t40 = gm_l9;
                        {
                            {
                                memmove(((uint8_t *)&F.l10), (((uint8_t *)t38) + (uintptr_t)t40 * 48), 48);
                                void * t41 = (void *)((uint8_t *)&F.l7);
                                void * t42 = gm_l0;
                                void * t43 = GM_LD(void *, (((uint8_t *)t42) + 456));
                                uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 456) + 8));
                                uint32_t t45 = GM_LD(uint32_t, ((uint8_t *)&F.l10));
                                if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_src4tam33qo20j7, 65, 62);
                                gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)t43) + (uintptr_t)t45 * 200));
                                gm_tnpifv20irnph t47;
                                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t46);
                                gm_b16_8 t48 = gm_f_format_h4jcodi_sso7d0d((void *)NULL, cx, NULL, t47);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&t48));
                                gm_b0_1 t50 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t41, t49);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 65, 13);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t51 = gm_l9;
                    uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t52;
                }
            }
gm_lb4:;
            void * t53 = gm_l0;
            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 456));
            uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 456) + 8));
            uint32_t t56 = gm_l1;
            if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_src4tam33qo20j7, 66, 21);
            gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)t54) + (uintptr_t)t56 * 200));
            gm_l11 = t57;
            {
                gm_tl874t2atnlh3 t58 = gm_l5;
                gm_b16_8 t59 = gm_l11;
                gm_b16_8 t60 = gm_l6;
                gm_t6j6smj7qoctu t61;
                GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t59);
                GM_ST(gm_b16_8, ((uint8_t *)&t61 + 16), t60);
                gm_b16_8 t62 = gm_f_format_t68frbc_sso7d0d((void *)NULL, cx, NULL, &t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                gm_t4gut2c9fj1kt t64;
                gm_f_error_s6hn871_sso7d0d((void *)&t64, (void *)NULL, cx, NULL, t58, t63);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l12 = t64;
            }
            void * t65 = (void *)((uint8_t *)&F.l12);
            gm_tl874t2atnlh3 t66 = gm_l2;
            gm_b16_8 t67;
            GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sdscrog2npict));
            GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(22));
            gm_b0_1 t68 = gm_f_add_label_50fj7vv_sso7d0d((void *)NULL, cx, NULL, t65, t66, t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            uint8_t t70 = (t69 > ((uint64_t)1ULL));
            if (t70) {
                void * t71 = (void *)((uint8_t *)&F.l12);
                gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                gm_b16_8 t74;
                GM_ST(void *, (uint8_t *)&t74, (void *)(gm_sdsrtcf8ng48d));
                GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(5));
                gm_b16_8 t75 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t73, t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t76;
                GM_ST(gm_b16_8, ((uint8_t *)&t76 + 0), t75);
                gm_b16_8 t77 = gm_f_format_hp1rthv_sso7d0d((void *)NULL, cx, NULL, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
                gm_b0_1 t79 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t71, t78);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t80 = gm_l0;
                gm_b0_1 t81 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t80, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l12)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_tf5srh4mp4b3i t82;
            memset(&t82, 0, sizeof t82);
            gm_l14 = t82;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t83 = (uint8_t)!((((uint8_t *)&F.l4))[0] != 0);
            if (!t83) {
                goto gm_lb9;
            }
            uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
            gm_l13 = t84;
            uint64_t r85; bool o86 = __builtin_add_overflow(((uint64_t)8192ULL), ((uint64_t)1024ULL), &r85);
            if (o86) gm_trap("integer overflow in `+`", gm_src4tam33qo20j7, 73, 22);
            uint64_t t87 = r85;
            uint64_t t88 = gm_l13;
            uint64_t r89; bool o90 = __builtin_add_overflow(t87, t88, &r89);
            uint64_t t91 = o90 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r89;
            uint64_t t92 = (t91 > ((uint64_t)16384ULL) ? t91 : ((uint64_t)16384ULL));
            gm_tf5srh4mp4b3i t93;
            GM_ST(uint8_t, (uint8_t *)&t93 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t93 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t93 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t93), t92);
            ((uint8_t *)&t93)[8] = 1;
            gm_l14 = t93;
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 61, 5);
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t94 = gm_l14;
    F.ret = t94;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_stack_target_7vr78v6(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stack_target_7vr78v6 F;
    void * gm_l0; /* a */
    void * gm_l1; /* e */
    uint32_t gm_l2; /* f */
    uint32_t gm_l3; /* f */
    void * gm_l4; /* x */
    uint32_t gm_l5; /* l */
    uint32_t gm_l7; /* levels */
    uint32_t gm_l8; /* local */
    uint32_t gm_l10; /* owner */
    uint32_t gm_l11; /* <tmp> */
    uint32_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    GM_STACK_CHECK(&F, 898u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t9805qtonbsag gm_l14;
    gm_tijr008e33o2m gm_l15;
    gm_tijr008e33o2m gm_l16;
    gm_tijr008e33o2m gm_l17;
    gm_tijr008e33o2m gm_l18;
    uint32_t gm_l19;
    gm_tdgfduqjheqdm gm_l20;
    gm_t9805qtonbsag gm_l21;
    void * t19 = gm_l1;
    {
        {
            {
                {
                    uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)27ULL));
                    if (!t21) {
                        goto gm_lb4;
                    }
                    uint32_t t22 = GM_LD(uint32_t, ((((uint8_t *)t19) + 8) + 8));
                    gm_l2 = t22;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)28ULL));
                    if (!t24) {
                        goto gm_lb5;
                    }
                    uint32_t t25 = GM_LD(uint32_t, ((((uint8_t *)t19) + 8) + 8));
                    gm_l2 = t25;
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            uint32_t t26 = gm_l2;
            gm_t9805qtonbsag t27;
            GM_ST(uint8_t, (uint8_t *)&t27 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t27 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t27), t26);
            ((uint8_t *)&t27)[4] = 1;
            gm_l14 = t27;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)33ULL));
            if (!t29) {
                goto gm_lb6;
            }
            void * t30 = GM_LD(void *, (((((uint8_t *)t19) + 8) + 8) + 8));
            gm_l4 = t30;
            void * t31 = gm_l0;
            void * t32 = gm_l4;
            gm_t9805qtonbsag t33 = gm_f_stack_target_7vr78v6(t31, t32);
            gm_l14 = t33;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)15ULL));
            if (!t35) {
                goto gm_lb7;
            }
            uint32_t t36 = GM_LD(uint32_t, ((((uint8_t *)t19) + 8) + 8));
            gm_l5 = t36;
            void * t37 = gm_l0;
            void * t38 = GM_LD(void *, (((uint8_t *)t37) + 8));
            uint64_t t39 = GM_LD(uint64_t, ((((uint8_t *)t37) + 8) + 8));
            uint64_t t40 = (uint64_t)((uint64_t)t39 - (uint64_t)((uint64_t)1ULL));
            uint8_t t41 = (t40 < t39);
            if (t41) {
                gm_tha5675rv512q t42 = GM_LD(gm_tha5675rv512q, (((uint8_t *)t38) + (uintptr_t)t40 * 48));
                GM_ST(uint8_t, (uint8_t *)&gm_l15 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l15 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l15 + 52, 0);
                GM_ST(gm_tha5675rv512q, ((uint8_t *)&gm_l15), t42);
                ((uint8_t *)&gm_l15)[48] = 1;
            } else {
                memset(&gm_l15, 0, sizeof gm_l15);
            }
            memmove(((uint8_t *)&gm_l16), ((uint8_t *)&gm_l15), 56);
            uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l16))[48] != 0);
            if (t43) {
                memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l16), 48);
            } else {
                gm_t9805qtonbsag t44;
                memset(&t44, 0, sizeof t44);
                F.ret = t44;
                goto gm_fret;
            }
            void * t45 = (void *)(((uint8_t *)&F.l6) + 8);
            uint32_t t46 = gm_l5;
            gm_t9805qtonbsag t47 = gm_f_bound_of_sn02ojm(t45, t46);
            gm_l14 = t47;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)16ULL));
            if (!t49) {
                goto gm_lb8;
            }
            uint32_t t50 = GM_LD(uint32_t, ((((uint8_t *)t19) + 8) + 8));
            gm_l7 = t50;
            uint32_t t51 = GM_LD(uint32_t, (((((uint8_t *)t19) + 8) + 8) + 4));
            gm_l8 = t51;
            void * t52 = gm_l0;
            void * t53 = GM_LD(void *, (((uint8_t *)t52) + 8));
            uint64_t t54 = GM_LD(uint64_t, ((((uint8_t *)t52) + 8) + 8));
            uint64_t t55 = (uint64_t)((uint64_t)t54 - (uint64_t)((uint64_t)1ULL));
            uint8_t t56 = (t55 < t54);
            if (t56) {
                gm_tha5675rv512q t57 = GM_LD(gm_tha5675rv512q, (((uint8_t *)t53) + (uintptr_t)t55 * 48));
                GM_ST(uint8_t, (uint8_t *)&gm_l17 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l17 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l17 + 52, 0);
                GM_ST(gm_tha5675rv512q, ((uint8_t *)&gm_l17), t57);
                ((uint8_t *)&gm_l17)[48] = 1;
            } else {
                memset(&gm_l17, 0, sizeof gm_l17);
            }
            memmove(((uint8_t *)&gm_l18), ((uint8_t *)&gm_l17), 56);
            uint8_t t58 = (uint8_t)((((uint8_t *)&gm_l18))[48] != 0);
            if (t58) {
                memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l18), 48);
            } else {
                gm_t9805qtonbsag t59;
                memset(&t59, 0, sizeof t59);
                F.ret = t59;
                goto gm_fret;
            }
            uint32_t t60 = GM_LD(uint32_t, ((uint8_t *)&F.l9));
            gm_l10 = t60;
            gm_l12 = ((uint32_t)0ULL);
            uint32_t t61 = gm_l7;
            gm_l11 = t61;
            {
                for (;;) {
                    uint32_t t62 = gm_l12;
                    uint32_t t63 = gm_l11;
                    uint8_t t64 = (t62 < t63);
                    if (!t64) {
                        goto gm_lb9;
                    }
                    {
                        {
                            {
                                void * t65 = gm_l0;
                                void * t66 = GM_LD(void *, ((uint8_t *)t65));
                                uint32_t t67 = gm_l10;
                                gm_f_def_of_m512sbu((void *)&gm_l20, t66, t67);
                                gm_t9805qtonbsag t68 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l20) + 48));
                                gm_l21 = t68;
                                uint8_t t69 = (uint8_t)((((uint8_t *)&gm_l21))[4] != 0);
                                if (t69) {
                                    uint32_t t70 = GM_LD(uint32_t, ((uint8_t *)&gm_l21));
                                    gm_l19 = t70;
                                } else {
                                    gm_t9805qtonbsag t71;
                                    memset(&t71, 0, sizeof t71);
                                    F.ret = t71;
                                    goto gm_fret;
                                }
                                uint32_t t72 = gm_l19;
                                gm_l10 = t72;
                                goto gm_lb12;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 146, 9);
                        }
gm_lb12:;
                    }
gm_lb11:;
                    uint32_t t73 = gm_l12;
                    uint32_t t74 = (uint32_t)((uint32_t)t73 + (uint32_t)((uint32_t)1ULL));
                    gm_l12 = t74;
                }
            }
gm_lb9:;
            void * t75 = gm_l0;
            uint64_t t76 = GM_LD(uint64_t, ((((uint8_t *)t75) + 8) + 8));
            gm_l13 = t76;
            {
                for (;;) {
                    uint64_t t77 = gm_l13;
                    uint8_t t78 = (t77 > ((uint64_t)0ULL));
                    if (!t78) {
                        goto gm_lb14;
                    }
                    {
                        uint64_t t79 = gm_l13;
                        uint64_t x82 = t79;
                        uint64_t r80 = (uint64_t)(x82 - ((uint64_t)1ULL)); bool o81 = r80 > x82;
                        if (o81) gm_trap("integer overflow in `-`", gm_src4tam33qo20j7, 151, 13);
                        uint64_t t83 = r80;
                        gm_l13 = t83;
                        void * t84 = gm_l0;
                        void * t85 = GM_LD(void *, (((uint8_t *)t84) + 8));
                        uint64_t t86 = GM_LD(uint64_t, ((((uint8_t *)t84) + 8) + 8));
                        uint64_t t87 = gm_l13;
                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_src4tam33qo20j7, 152, 16);
                        uint32_t t88 = GM_LD(uint32_t, (((uint8_t *)t85) + (uintptr_t)t87 * 48));
                        uint32_t t89 = gm_l10;
                        uint8_t t90 = ((t88 == t89));
                        if (t90) {
                            void * t91 = gm_l0;
                            void * t92 = GM_LD(void *, (((uint8_t *)t91) + 8));
                            uint64_t t93 = GM_LD(uint64_t, ((((uint8_t *)t91) + 8) + 8));
                            uint64_t t94 = gm_l13;
                            if ((uintptr_t)t94 >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)t94, t93, gm_src4tam33qo20j7, 152, 56);
                            void * t95 = (void *)((((uint8_t *)t92) + (uintptr_t)t94 * 48) + 8);
                            uint32_t t96 = gm_l8;
                            gm_t9805qtonbsag t97 = gm_f_bound_of_sn02ojm(t95, t96);
                            F.ret = t97;
                            goto gm_fret;
                        }
                    }
gm_lb16:;
                }
            }
gm_lb14:;
            gm_t9805qtonbsag t98;
            memset(&t98, 0, sizeof t98);
            gm_l14 = t98;
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_t9805qtonbsag t99;
            memset(&t99, 0, sizeof t99);
            gm_l14 = t99;
            goto gm_lb1;
        }
gm_lb17:;
        gm_trap("no match arm matched the scrutinee", gm_src4tam33qo20j7, 136, 66);
    }
gm_lb1:;
    gm_t9805qtonbsag t100 = gm_l14;
    F.ret = t100;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
