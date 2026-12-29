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
typedef struct { _Alignas(8) uint8_t b[0]; } gm_b0_8;
typedef struct { _Alignas(8) uint8_t b[16]; } gm_b16_8;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; } gm_c3c901bgg39_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k62l5unvg3b_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kab2j15a6bl_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kbhckstt7he_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kuohpul0pc6_t;
typedef struct { uint8_t a[8]; } gm_t2doi72kmmlil;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; uint8_t f4; uint8_t f5; } gm_t4q2b5ibsrdik;
typedef struct { uint8_t a[32]; } gm_t7mlrlibdq1ja;
typedef struct { int64_t f0; uint8_t f1; uint8_t pe[7]; } gm_t913bb735pvt5;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t a[8]; } gm_tg8e8rhc3qio9;
typedef struct { uint8_t a[1]; } gm_tivanu2mfcv6o;
typedef struct { int64_t f0; } gm_tm98ap4112hee;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint8_t a[64]; } gm_tsn02dhhitgs4;
typedef struct { gm_b16_8 a[9]; } gm_t142fel6vb03l;
_Static_assert(sizeof(gm_t2doi72kmmlil) == 8 && _Alignof(gm_t2doi72kmmlil) == 1 && offsetof(gm_t2doi72kmmlil, a) == 0, "layout of `[8]u8`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_b16_8 v1; } f1; } gm_t3ujhu6qph7de;
_Static_assert(sizeof(gm_t4q2b5ibsrdik) == 6 && _Alignof(gm_t4q2b5ibsrdik) == 1 && offsetof(gm_t4q2b5ibsrdik, f0) == 0 && offsetof(gm_t4q2b5ibsrdik, f1) == 1 && offsetof(gm_t4q2b5ibsrdik, f2) == 2 && offsetof(gm_t4q2b5ibsrdik, f3) == 3 && offsetof(gm_t4q2b5ibsrdik, f4) == 4 && offsetof(gm_t4q2b5ibsrdik, f5) == 5, "layout of `OpenOptions`");
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; int64_t f2; uint32_t f3; uint8_t pe[4]; } gm_t5j14m8ru132p;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_b16_8 v1; } f1; } gm_t5uv522f0p612;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_tm98ap4112hee v1; } f1; } gm_t62ebbi2i5rkd;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t7mlrlibdq1ja) == 32 && _Alignof(gm_t7mlrlibdq1ja) == 1 && offsetof(gm_t7mlrlibdq1ja, a) == 0, "layout of `[32]u8`");
_Static_assert(sizeof(gm_t913bb735pvt5) == 16 && _Alignof(gm_t913bb735pvt5) == 8 && offsetof(gm_t913bb735pvt5, f0) == 0 && offsetof(gm_t913bb735pvt5, f1) == 8, "layout of `?i64`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_b16_8 a[4]; } gm_tdmi4fk9nhqa7;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tg8e8rhc3qio9) == 32 && _Alignof(gm_tg8e8rhc3qio9) == 4 && offsetof(gm_tg8e8rhc3qio9, a) == 0, "layout of `[8]u32`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; uint64_t v1; } f1; } gm_thf5kr0is9u9i;
typedef struct { gm_b16_8 a[10]; } gm_thr4tus9rimig;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; gm_b16_8 f2; gm_b16_8 f3; } gm_tipro5npl6rd8;
_Static_assert(sizeof(gm_tivanu2mfcv6o) == 1 && _Alignof(gm_tivanu2mfcv6o) == 1 && offsetof(gm_tivanu2mfcv6o, a) == 0, "layout of `[1]u8`");
typedef struct { gm_b16_8 a[5]; } gm_tjgkb0mi112kg;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
_Static_assert(sizeof(gm_tm98ap4112hee) == 8 && _Alignof(gm_tm98ap4112hee) == 8 && offsetof(gm_tm98ap4112hee, f0) == 0, "layout of `File`");
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 a[1]; } gm_tpmdr2hmdhsqr;
typedef struct { gm_tg8e8rhc3qio9 f0; gm_tsn02dhhitgs4 f1; uint64_t f2; uint64_t f3; } gm_tq14qvifgdvpm;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[3]; uint32_t f2; } gm_tr8t556c30a53;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_tsn02dhhitgs4) == 64 && _Alignof(gm_tsn02dhhitgs4) == 1 && offsetof(gm_tsn02dhhitgs4, a) == 0, "layout of `[64]u8`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; } f1; } gm_ttln0d0hd70en;
_Static_assert(sizeof(gm_t142fel6vb03l) == 144 && _Alignof(gm_t142fel6vb03l) == 8 && offsetof(gm_t142fel6vb03l, a) == 0, "layout of `[9]string`");
_Static_assert(sizeof(gm_t3ujhu6qph7de) == 24 && _Alignof(gm_t3ujhu6qph7de) == 8 && offsetof(gm_t3ujhu6qph7de, f0) == 0 && offsetof(gm_t3ujhu6qph7de, f1) == 8, "layout of `string!string`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_trqfvmjtt4sij v1; } f1; } gm_t470aqkia5212;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_tr8t556c30a53 v1; } f1; } gm_t4eq5458r6e77;
_Static_assert(sizeof(gm_t5j14m8ru132p) == 32 && _Alignof(gm_t5j14m8ru132p) == 8 && offsetof(gm_t5j14m8ru132p, f0) == 0 && offsetof(gm_t5j14m8ru132p, f1) == 8 && offsetof(gm_t5j14m8ru132p, f2) == 16 && offsetof(gm_t5j14m8ru132p, f3) == 24, "layout of `FileInfo`");
_Static_assert(sizeof(gm_t5uv522f0p612) == 24 && _Alignof(gm_t5uv522f0p612) == 8 && offsetof(gm_t5uv522f0p612, f0) == 0 && offsetof(gm_t5uv522f0p612, f1) == 8, "layout of `IoError![]u8`");
_Static_assert(sizeof(gm_t62ebbi2i5rkd) == 16 && _Alignof(gm_t62ebbi2i5rkd) == 8 && offsetof(gm_t62ebbi2i5rkd, f0) == 0 && offsetof(gm_t62ebbi2i5rkd, f1) == 8, "layout of `IoError!File`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tdmi4fk9nhqa7) == 64 && _Alignof(gm_tdmi4fk9nhqa7) == 8 && offsetof(gm_tdmi4fk9nhqa7, a) == 0, "layout of `[4]string`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_tibupt4dmcqai v1; } f1; } gm_te2n4j2vtm53d;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thf5kr0is9u9i) == 16 && _Alignof(gm_thf5kr0is9u9i) == 8 && offsetof(gm_thf5kr0is9u9i, f0) == 0 && offsetof(gm_thf5kr0is9u9i, f1) == 8, "layout of `IoError!usize`");
_Static_assert(sizeof(gm_thr4tus9rimig) == 160 && _Alignof(gm_thr4tus9rimig) == 8 && offsetof(gm_thr4tus9rimig, a) == 0, "layout of `[10]string`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_t5j14m8ru132p v1; } f1; } gm_tih6h4avv5nrb;
_Static_assert(sizeof(gm_tipro5npl6rd8) == 40 && _Alignof(gm_tipro5npl6rd8) == 8 && offsetof(gm_tipro5npl6rd8, f0) == 0 && offsetof(gm_tipro5npl6rd8, f1) == 4 && offsetof(gm_tipro5npl6rd8, f2) == 8 && offsetof(gm_tipro5npl6rd8, f3) == 24, "layout of `Ran`");
_Static_assert(sizeof(gm_tjgkb0mi112kg) == 80 && _Alignof(gm_tjgkb0mi112kg) == 8 && offsetof(gm_tjgkb0mi112kg, a) == 0, "layout of `[5]string`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; } gm_tji6flc1b40vj;
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_th2lqbo77pvsc f2; } gm_tmf08dt0mom0q;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpmdr2hmdhsqr) == 16 && _Alignof(gm_tpmdr2hmdhsqr) == 8 && offsetof(gm_tpmdr2hmdhsqr, a) == 0, "layout of `[1]string`");
_Static_assert(sizeof(gm_tq14qvifgdvpm) == 112 && _Alignof(gm_tq14qvifgdvpm) == 8 && offsetof(gm_tq14qvifgdvpm, f0) == 0 && offsetof(gm_tq14qvifgdvpm, f1) == 32 && offsetof(gm_tq14qvifgdvpm, f2) == 96 && offsetof(gm_tq14qvifgdvpm, f3) == 104, "layout of `Sha256`");
_Static_assert(sizeof(gm_tr8t556c30a53) == 24 && _Alignof(gm_tr8t556c30a53) == 8 && offsetof(gm_tr8t556c30a53, f0) == 0 && offsetof(gm_tr8t556c30a53, f1) == 16 && offsetof(gm_tr8t556c30a53, f2) == 20, "layout of `WalkEntry`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ttln0d0hd70en) == 12 && _Alignof(gm_ttln0d0hd70en) == 4 && offsetof(gm_ttln0d0hd70en, f0) == 0 && offsetof(gm_ttln0d0hd70en, f1) == 4, "layout of `IoError!()`");
_Static_assert(sizeof(gm_t470aqkia5212) == 48 && _Alignof(gm_t470aqkia5212) == 8 && offsetof(gm_t470aqkia5212, f0) == 0 && offsetof(gm_t470aqkia5212, f1) == 8, "layout of `string!List(string)`");
_Static_assert(sizeof(gm_t4eq5458r6e77) == 32 && _Alignof(gm_t4eq5458r6e77) == 8 && offsetof(gm_t4eq5458r6e77, f0) == 0 && offsetof(gm_t4eq5458r6e77, f1) == 8, "layout of `IoError!WalkEntry`");
_Static_assert(sizeof(gm_te2n4j2vtm53d) == 32 && _Alignof(gm_te2n4j2vtm53d) == 8 && offsetof(gm_te2n4j2vtm53d, f0) == 0 && offsetof(gm_te2n4j2vtm53d, f1) == 8, "layout of `IoError!Entry`");
_Static_assert(sizeof(gm_tih6h4avv5nrb) == 40 && _Alignof(gm_tih6h4avv5nrb) == 8 && offsetof(gm_tih6h4avv5nrb, f0) == 0 && offsetof(gm_tih6h4avv5nrb, f1) == 8, "layout of `IoError!FileInfo`");
_Static_assert(sizeof(gm_tji6flc1b40vj) == 56 && _Alignof(gm_tji6flc1b40vj) == 8 && offsetof(gm_tji6flc1b40vj, f0) == 0 && offsetof(gm_tji6flc1b40vj, f1) == 16 && offsetof(gm_tji6flc1b40vj, f2) == 32, "layout of `TreeEntry`");
_Static_assert(sizeof(gm_tmf08dt0mom0q) == 104 && _Alignof(gm_tmf08dt0mom0q) == 8 && offsetof(gm_tmf08dt0mom0q, f0) == 0 && offsetof(gm_tmf08dt0mom0q, f1) == 40 && offsetof(gm_tmf08dt0mom0q, f2) == 80, "layout of `Refs`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tmf08dt0mom0q v1; } f1; } gm_tv61mo81rn7eb;
_Static_assert(sizeof(gm_tv61mo81rn7eb) == 112 && _Alignof(gm_tv61mo81rn7eb) == 8 && offsetof(gm_tv61mo81rn7eb, f0) == 0 && offsetof(gm_tv61mo81rn7eb, f1) == 8, "layout of `string!Refs`");
struct gm_fr_apply_mode_u1ufilq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_archive_dir_srvvp3g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_check_link_chains_sttldqn {
    gm_frame h;
    gm_tji6flc1b40vj l4; /* e */
    gm_trqfvmjtt4sij l6; /* dir */
    gm_tl572d7579hns ret;
    gm_b0_1 w1;
};
struct gm_fr_check_link_glakqpq {
    gm_frame h;
    uint64_t l3; /* depth */
    gm_tl572d7579hns ret;
    gm_b0_1 w0;
};
struct gm_fr_checkout_dir_mvijcuu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_checkout_j42th18 {
    gm_frame h;
    gm_thr4tus9rimig l7; /* args */
    gm_tl572d7579hns ret;
};
struct gm_fr_collect_entries_al4dgqv {
    gm_frame h;
    gm_b16_8 l0; /* root */
    gm_trqfvmjtt4sij l3; /* names */
    gm_trqfvmjtt4sij l4; /* kinds */
    gm_tl572d7579hns ret;
    gm_b0_1 w0;
};
struct gm_fr_contains_gkki4kq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_db_tssgvk0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_downloads_vdenqu5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_dupe_g9iqpvn {
    gm_frame h;
    gm_tb40qn7hk0tl9 l1; /* site */
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_gu7qoap {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_n1oc8gq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qncp3l3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vt6lar6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_vogsd72 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fetch_mirror_q06gvv0 {
    gm_frame h;
    gm_tdmi4fk9nhqa7 l3; /* init_args */
    gm_t142fel6vb03l l4; /* args */
    gm_tl572d7579hns ret;
};
struct gm_fr_fn_8khn838 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_fn_h8p4ukt {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_ic894he {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_fn_klopsmo {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_for_body_36hlp7s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_48j23nk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_jhm4cip {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_k1ice0u {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_li1e9pi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_rb4acgi {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* parts */
    gm_b0_1 ret;
    gm_b0_1 w0;
};
struct gm_fr_for_body_sc4ajse {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_uffukrf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_ukps8ob {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* parts */
    gm_b0_1 ret;
    gm_b0_1 w0;
};
struct gm_fr_format_04pispc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5uun4vl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9di2rrs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_anrgoqv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c31q7f8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_cibac8a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_d5h9av5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_d801g52 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_dr7jgt6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gp81iq6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hedon8i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ij4da0d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_nvg3me5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_u5g4crs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_git_uu8ibkt {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* argv */
    gm_tipro5npl6rd8 l8; /* r */
    gm_t3ujhu6qph7de ret;
};
struct gm_fr_has_prefix_mjtt9e0 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_hex_euih242 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_init_s32ien0 {
    gm_frame h;
    gm_tq14qvifgdvpm ret;
};
struct gm_fr_inside_scope_9629nbr {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* s */
    uint8_t ret;
};
struct gm_fr_io_message_p7jbrea {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_is_dir_2kkkskr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_dir_6sd3mnh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_file_0k0up67 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_file_tcuv9rv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_join_sb1m5es {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_last_used_6quhcig {
    gm_frame h;
    gm_t913bb735pvt5 ret;
};
struct gm_fr_le_bytes_r7p21h4 {
    gm_frame h;
    gm_t2doi72kmmlil ret;
};
struct gm_fr_link_at_qflj1mk {
    gm_frame h;
    gm_tji6flc1b40vj l5; /* e */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_link_target_lkg20fb {
    gm_frame h;
    gm_t3ujhu6qph7de ret;
};
struct gm_fr_list_69se6ht {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_8nlen85 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_b7l80f8 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_refs_j3is1o5 {
    gm_frame h;
    gm_tjgkb0mi112kg l1; /* args */
    gm_tmf08dt0mom0q l3; /* refs */
    gm_tv61mo81rn7eb ret;
    gm_b0_1 w0;
};
struct gm_fr_list_vg4gp98 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_make_2ip78bj {
    gm_frame h;
    gm_tb40qn7hk0tl9 l1; /* site */
    gm_b16_8 ret;
};
struct gm_fr_make_read_only_a29eok8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_make_writable_6uascrq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_mark_used_5dtkpil {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_on_scope_path_cqfi2g2 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* s */
    uint8_t ret;
};
struct gm_fr_parent_4i83qet {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_path_names_j9i34l1 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* names */
    gm_trqfvmjtt4sij ret;
    gm_b0_1 w0;
};
struct gm_fr_pop_vr08sii {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_af3r83c {
    gm_frame h;
    gm_tji6flc1b40vj l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_htd7vjn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_p9io1lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vnejmrp {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_read_message_6p6ba86 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_7c10m5i {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_jobmje4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_mkqn41e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ss9nsh7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_remote_tags_rssa7s7 {
    gm_frame h;
    gm_tjgkb0mi112kg l1; /* args */
    gm_trqfvmjtt4sij l5; /* tags */
    gm_t470aqkia5212 ret;
    gm_b0_1 w0;
};
struct gm_fr_remove_tree_rp98g1s {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_repo_dir_name_6927pg7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_resolve_within_c8j2tbk {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_rev_parse_3l092b4 {
    gm_frame h;
    gm_tdmi4fk9nhqa7 l3; /* args */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_sanitize_modes_mvteloh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_scoped_checksum_c8n8p84 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* entries */
    gm_trqfvmjtt4sij l3; /* scopes */
    gm_tq14qvifgdvpm l7; /* h */
    gm_tji6flc1b40vj l12; /* e */
    gm_t3ujhu6qph7de ret;
};
struct gm_fr_sha256_hex_4vhcm7o {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_sort_by_5d2ijcl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_stamp_of_li2ggn0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_store_for_package_347124r {
    gm_frame h;
    gm_tnpifv20irnph ret;
};
struct gm_fr_sum_ugu720i {
    gm_frame h;
    gm_tq14qvifgdvpm l1; /* s */
    gm_t7mlrlibdq1ja ret;
};
struct gm_fr_tree_checksum_k6o2imm {
    gm_frame h;
    gm_t3ujhu6qph7de ret;
};
struct gm_fr_trim_fdrfe6i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_walk_modes_a6t3e94 {
    gm_frame h;
    gm_closure l1; /* adjust */
    gm_b0_1 ret;
    gm_b0_1 w0;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b16_8 gm_f_alloc_slice_o3rkdn6(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_alloc_slice_o3rkdn6_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_apply_mode_u1ufilq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_archive_dir_srvvp3g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_archive_dir_srvvp3g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_cache_dir_81h90qu(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_cache_dir_81h90qu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_check_link_chains_sttldqn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_check_link_chains_sttldqn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_check_link_glakqpq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_check_link_glakqpq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_checkout_dir_mvijcuu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_checkout_dir_mvijcuu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_checkout_j42th18(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_checkout_j42th18_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_collect_entries_al4dgqv(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) void gm_f_collect_entries_al4dgqv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_db_tssgvk0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_db_tssgvk0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_50denkn(gm_toe5fmr3vvf4d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_downloads_vdenqu5(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_downloads_vdenqu5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dupe_g9iqpvn(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dupe_g9iqpvn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gu7qoap(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n1oc8gq(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qncp3l3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vt6lar6(void);
__attribute__((aligned(4))) gm_b16_8 gm_f_encode_5vdm6fh(gm_b16_8 a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_entries_44o5n9f_sdfd5c3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_entries_44o5n9f_su9jgss(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_fetch_mirror_q06gvv0(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_fetch_mirror_q06gvv0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_final_rg5ko3p(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint32_t gm_f_fn_8khn838(uint32_t a0, uint8_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_h8p4ukt(void * a0, void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_fn_ic894he(uint32_t a0, uint8_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_fn_klopsmo(uint32_t a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_36hlp7s(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_36hlp7s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_48j23nk(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_48j23nk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_jhm4cip(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_k1ice0u(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_li1e9pi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_rb4acgi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_rb4acgi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_sc4ajse(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_sc4ajse_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_uffukrf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_uffukrf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_ukps8ob(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_04pispc(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_04pispc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5uun4vl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5uun4vl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_anrgoqv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_anrgoqv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c31q7f8(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c31q7f8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cibac8a(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d5h9av5(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d5h9av5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d801g52(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d801g52_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dr7jgt6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dr7jgt6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gp81iq6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gp81iq6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hedon8i(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hedon8i_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ij4da0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ij4da0d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nvg3me5(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nvg3me5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u5g4crs(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u5g4crs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_git_uu8ibkt(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_git_uu8ibkt_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_has_prefix_mjtt9e0(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hex_euih242(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hex_euih242_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_init_s32ien0(void *gm_out);
__attribute__((aligned(4))) uint8_t gm_f_inside_scope_9629nbr(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_introsort_1bllg4s(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_io_message_p7jbrea(gm_toe5fmr3vvf4d a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_dir_2kkkskr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_dir_6sd3mnh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_0k0up67(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_tcuv9rv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_last_used_6quhcig(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_t2doi72kmmlil gm_f_le_bytes_r7p21h4(uint64_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s31bjt1(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_s8f9sfj(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lines_9uns0k2_samvo8i(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_link_at_qflj1mk(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_link_at_qflj1mk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_link_target_lkg20fb(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_link_target_lkg20fb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_list_69se6ht(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_69se6ht_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_8nlen85(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_8nlen85_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_b7l80f8(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_b7l80f8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_list_refs_j3is1o5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_list_refs_j3is1o5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_list_vg4gp98(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vg4gp98_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1);
__attribute__((aligned(4))) void gm_f_make_dirs_gbp8nfr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_make_dirs_gbp8nfr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_read_only_a29eok8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_read_only_a29eok8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_writable_6uascrq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_writable_6uascrq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_mark_used_5dtkpil(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_mark_used_5dtkpil_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_on_scope_path_cqfi2g2(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_parent_4i83qet(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_parent_4i83qet_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parent_lk0iero(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parent_lk0iero_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_path_names_j9i34l1(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_path_names_j9i34l1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_vr08sii(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_private_name_83ij38e(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_private_name_83ij38e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_af3r83c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_af3r83c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_htd7vjn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_htd7vjn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_p9io1lk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_p9io1lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vnejmrp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vnejmrp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_read_all_r9rh9qd(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_read_all_r9rh9qd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_read_message_6p6ba86(gm_toe5fmr3vvf4d a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7c10m5i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7c10m5i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_jobmje4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_jobmje4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mkqn41e(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mkqn41e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ss9nsh7(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ss9nsh7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_remote_tags_rssa7s7(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_all_h0k1qkh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_all_h0k1qkh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_tree_rp98g1s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_tree_rp98g1s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_repo_dir_name_6927pg7(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_repo_dir_name_6927pg7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_resolve_within_c8j2tbk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, void * a4);
__attribute__((aligned(4))) uint8_t gm_f_resolve_within_c8j2tbk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, void * a4);
__attribute__((aligned(4))) void gm_f_rev_parse_3l092b4(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_rev_parse_3l092b4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_run_mj5dobu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_run_mj5dobu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sanitize_modes_mvteloh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sanitize_modes_mvteloh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_scoped_checksum_c8n8p84(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_scoped_checksum_c8n8p84_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_sha256_hex_4vhcm7o(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_sha256_hex_4vhcm7o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_sort_by_5d2ijcl(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s4ph4vg(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s57093f(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s5lpdkb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s5rkise(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s97kn74(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s9b9o79(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_sg7v5gm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_svuon5p(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_stamp_of_li2ggn0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_stamp_of_li2ggn0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_store_for_package_347124r(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_store_for_package_347124r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_strip_prefix_b4949s8(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_sum_ugu720i(void *gm_out, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_tree_checksum_k6o2imm(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_tree_checksum_k6o2imm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_6sjv6rg(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_179crak(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_update_pn3fq6a(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_walk_g6a3h3s_s2l7oni(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_walk_modes_a6t3e94(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_walk_modes_a6t3e94_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1);
inline bool gm_lt0iqiubfm7e(const uint8_t *a, const uint8_t *b);
extern const gm_c3c901bgg39_t gm_c3c901bgg39[1] __attribute__((aligned(8)));
extern void *const gm_hl7rod30noq3[];
extern void *const gm_hl7rod30noq3_sso7d0d[];
extern void *const gm_hl8de5ej964s[];
extern void *const gm_hl8ubgvihbvs[];
extern void *const gm_hl8ubgvihbvs_sso7d0d[];
extern void *const gm_hla29ksgbbgu[];
extern void *const gm_hla29ksgbbgu_sso7d0d[];
extern void *const gm_hlah2egrpmbv[];
extern void *const gm_hlfhtq9vee81[];
extern void *const gm_hlfhtq9vee81_sso7d0d[];
extern void *const gm_hlih7qr8m3nf[];
extern void *const gm_hlnpsk6nk0it[];
extern void *const gm_hlnpsk6nk0it_sso7d0d[];
extern void *const gm_hlusqsd00u9k[];
extern const gm_k62l5unvg3b_t gm_k62l5unvg3b[1] __attribute__((aligned(8)));
extern const gm_kab2j15a6bl_t gm_kab2j15a6bl[1] __attribute__((aligned(8)));
extern const gm_kbhckstt7he_t gm_kbhckstt7he[1] __attribute__((aligned(8)));
extern const gm_kuohpul0pc6_t gm_kuohpul0pc6[1] __attribute__((aligned(8)));
extern const uint8_t gm_s0k6ioi39f878[4];
extern const uint8_t gm_s0tnnm2dhgmh2[25];
extern const uint8_t gm_s205esok2u8pk[4];
extern const uint8_t gm_s2df2fvelno2h[7];
extern const uint8_t gm_s2nj060fs0sf4[6];
extern const uint8_t gm_s2sfjihvaabi3[9];
extern const uint8_t gm_s2u7kalhku9i5[152];
extern const uint8_t gm_s41sdeqq056ae[9];
extern const uint8_t gm_s433110cvrv0u[5];
extern const uint8_t gm_s46khuklhbvqd[21];
extern const uint8_t gm_s48n17gh1k2md[3];
extern const uint8_t gm_s4ehfliahvei9[6];
extern const uint8_t gm_s4vd6e3mkiiso[3];
extern const uint8_t gm_s5bh8t3p9l4nk[16];
extern const uint8_t gm_s5hom3aej4i0k[10];
extern const uint8_t gm_s615gqen9ca7q[16];
extern const uint8_t gm_s6kdp6nkaj7o9[12];
extern const uint8_t gm_s6pgabt9io52p[132];
extern const uint8_t gm_s6pnfrub0rj1t[6];
extern const uint8_t gm_s8ph5bt10ogvd[10];
extern const uint8_t gm_s91ab3v9oinn7[11];
extern const uint8_t gm_s9ok67plsnbj1[7];
extern const uint8_t gm_s9pknf9g05okt[3];
extern const uint8_t gm_sa2h9vonan0ma[4];
extern const uint8_t gm_sa64nb2j51s60[19];
extern const uint8_t gm_sb423ab672pgh[8];
extern const uint8_t gm_sb86a9k7pfmnh[22];
extern const uint8_t gm_sbpcdsg6ifd91[5];
extern const uint8_t gm_sc3p6dp1skc87[8];
extern const uint8_t gm_scommn379heqq[14];
extern const uint8_t gm_sdmdremodiqov[25];
extern const uint8_t gm_sdvrfjnpjiquk[20];
extern const uint8_t gm_seplj9699cert[10];
extern const uint8_t gm_sf9hl2ppv6mim[8];
extern const uint8_t gm_sffd375a90o1u[3];
extern const uint8_t gm_sg9gm9epbpvie[22];
extern const uint8_t gm_sgetvvdiqkhsm[18];
extern const uint8_t gm_sghautilepqio[13];
extern const uint8_t gm_sh7dbt4gdrljc[19];
extern const uint8_t gm_sha7302s2fme2[18];
extern const uint8_t gm_si33msf4t0sbn[8];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_sksgae11pvk6p[2];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl7p035rs001b[27];
extern const uint8_t gm_snenkhfev166s[3];
extern const uint8_t gm_sns2lv549pkqt[53];
extern const uint8_t gm_soa7cbv241ih1[11];
extern const uint8_t gm_soso4l0tj1pgt[12];
extern const uint8_t gm_sp39731r4i1pk[10];
extern const uint8_t gm_sp4l42tpo6btg[11];
extern const uint8_t gm_sp7ec3ksfdilk[5];
extern const uint8_t gm_spkgb882eim6u[10];
extern const uint8_t gm_squ7ob8ltdkn4[20];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr7sfbbsona7q[10];
extern const uint8_t gm_sr899jbhl9noj[3];
extern const char gm_src3d0v42kavhv7[];
extern const char gm_srcbq9k9kvdokbf[];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcfjrpo4i6b0at[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srna48cropv35[65];
extern const uint8_t gm_srvc4tdn4aqfv[7];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const uint8_t gm_st3m5iduoqh8b[5];
extern const uint8_t gm_su2m3cb0nts7p[3];
extern const uint8_t gm_suass5sid4b6e[5];
extern const uint8_t gm_sv4jvo5eoeo8t[7];
extern const uint8_t gm_svbe9btc37i4e[13];
extern const uint8_t gm_svj5vmviieugq[9];
extern const uint8_t gm_svk1fq3llqdta[10];
extern const gm_tmpl gm_tpl0fpifsdum8e8;
extern const gm_tmpl gm_tpl1lvejpvpq0qh;
extern const gm_tmpl gm_tpl3l3u367o9nte;
extern const gm_tmpl gm_tpl6itong91gv3f;
extern const gm_tmpl gm_tplc0jhs849b438;
extern const gm_tmpl gm_tpldumo4kdlpj8p;
extern const gm_tmpl gm_tplhl4q6p2b5f92;
extern const gm_tmpl gm_tpljdnrgbsps94k;
extern const gm_tmpl gm_tpljqhtbatb6393;
extern const gm_tmpl gm_tpljtaapes6rh2u;
extern const gm_tmpl gm_tplqf2cda88og0i;
extern const gm_tmpl gm_tplsfkokuc5r1td;
extern const gm_tmpl gm_tplsogg2sp0m9p9;
extern const gm_tmpl gm_tplvonunpuh0kn8;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_db_tssgvk0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_db_tssgvk0 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* url */
    GM_STACK_CHECK(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_su2m3cb0nts7p));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(2));
    gm_b16_8 t5 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = gm_l1;
    gm_b16_8 t7 = gm_f_repo_dir_name_6927pg7((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t5, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_db_tssgvk0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_db_tssgvk0 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* url */
    GM_STACK_CHECK(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_su2m3cb0nts7p));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(2));
    gm_b16_8 t5 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = gm_l1;
    gm_b16_8 t7 = gm_f_repo_dir_name_6927pg7_sso7d0d((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t5, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_downloads_vdenqu5(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_downloads_vdenqu5 F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sa2h9vonan0ma));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b16_8 t5 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_downloads_vdenqu5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_downloads_vdenqu5 F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sa2h9vonan0ma));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b16_8 t5 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dupe_g9iqpvn(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_dupe_g9iqpvn F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l2; /* d */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b16_8 t3 = gm_f_alloc_slice_o3rkdn6((void *)NULL, cx, NULL, t2, ((uint64_t)1ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)a1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t3;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t5 = (t4 > ((uint64_t)0ULL));
    if (t5) {
        gm_b16_8 t6 = gm_l2;
        gm_b16_8 t7 = gm_l0;
        if (GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(void *, ((uint8_t *)&t7)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) * 1);
    }
    gm_b16_8 t8 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dupe_g9iqpvn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_dupe_g9iqpvn F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l2; /* d */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b16_8 t3 = gm_f_alloc_slice_o3rkdn6_sso7d0d((void *)NULL, cx, NULL, t2, ((uint64_t)1ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)a1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t3;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t5 = (t4 > ((uint64_t)0ULL));
    if (t5) {
        gm_b16_8 t6 = gm_l2;
        gm_b16_8 t7 = gm_l0;
        if (GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(void *, ((uint8_t *)&t7)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) * 1);
    }
    gm_b16_8 t8 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gu7qoap(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_gu7qoap F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n1oc8gq(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_n1oc8gq F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qncp3l3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qncp3l3 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vt6lar6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vt6lar6 F;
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
inline __attribute__((aligned(4))) uint32_t gm_f_fn_8khn838(uint32_t a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_8khn838 F;
    uint32_t gm_l0; /* mode */
    uint8_t gm_l1; /* _ */
    GM_STACK_CHECK_SHALLOW(&F, 25u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l0;
    uint32_t t3 = (uint32_t)~((uint32_t)146ULL);
    uint32_t t4 = (uint32_t)(t2 & t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fn_h8p4ukt(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_h8p4ukt F;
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
inline __attribute__((aligned(4))) uint32_t gm_f_fn_ic894he(uint32_t a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_ic894he F;
    uint32_t gm_l0; /* mode */
    uint8_t gm_l1; /* is_dir */
    GM_STACK_CHECK_SHALLOW(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l2;
    uint32_t t2 = gm_l0;
    uint32_t t3 = (uint32_t)(t2 & ((uint32_t)511ULL));
    uint8_t t4 = gm_l1;
    if (t4) {
        gm_l2 = ((uint32_t)448ULL);
    } else {
        gm_l2 = ((uint32_t)384ULL);
    }
    uint32_t t5 = gm_l2;
    uint32_t t6 = (uint32_t)(t3 | t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_fn_klopsmo(uint32_t a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_klopsmo F;
    uint32_t gm_l0; /* mode */
    uint8_t gm_l1; /* is_dir */
    GM_STACK_CHECK_SHALLOW(&F, 30u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t gm_l2;
    uint32_t t2 = gm_l0;
    uint8_t t3 = gm_l1;
    if (t3) {
        gm_l2 = ((uint32_t)448ULL);
    } else {
        gm_l2 = ((uint32_t)384ULL);
    }
    uint32_t t4 = gm_l2;
    uint32_t t5 = (uint32_t)(t2 | t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_48j23nk(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_48j23nk F;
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
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_for_body_rb4acgi *)((&F.h)->up))->l2);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 136, 9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_48j23nk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_48j23nk F;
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
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_for_body_rb4acgi *)((&F.h)->up))->l2);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 136, 9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_uffukrf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_uffukrf F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_check_link_chains_sttldqn *)((&F.h)->up))->l6);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 288, 9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_uffukrf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_uffukrf F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_check_link_chains_sttldqn *)((&F.h)->up))->l6);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 288, 9);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5uun4vl(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5uun4vl F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s46khuklhbvqd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1lvejpvpq0qh), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5uun4vl_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5uun4vl F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s46khuklhbvqd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(20));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1lvejpvpq0qh), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9di2rrs F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8ph5bt10ogvd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsfkokuc5r1td), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9di2rrs F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8ph5bt10ogvd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsfkokuc5r1td), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_anrgoqv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_anrgoqv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scommn379heqq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplc0jhs849b438), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_anrgoqv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_anrgoqv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scommn379heqq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplc0jhs849b438), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c31q7f8(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c31q7f8 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2nj060fs0sf4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljtaapes6rh2u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c31q7f8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c31q7f8 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2nj060fs0sf4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljtaapes6rh2u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cibac8a(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_cibac8a F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sa64nb2j51s60));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(18));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl6itong91gv3f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d5h9av5(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_d5h9av5 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_squ7ob8ltdkn4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpldumo4kdlpj8p), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d5h9av5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_d5h9av5 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_squ7ob8ltdkn4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpldumo4kdlpj8p), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d801g52(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_d801g52 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4ehfliahvei9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsogg2sp0m9p9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d801g52_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_d801g52 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4ehfliahvei9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplsogg2sp0m9p9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dr7jgt6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dr7jgt6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2sfjihvaabi3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhl4q6p2b5f92), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dr7jgt6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dr7jgt6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2sfjihvaabi3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhl4q6p2b5f92), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gp81iq6(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gp81iq6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc3p6dp1skc87));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3l3u367o9nte), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gp81iq6_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gp81iq6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc3p6dp1skc87));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3l3u367o9nte), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hedon8i(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hedon8i F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s6pgabt9io52p));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(131));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljdnrgbsps94k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hedon8i_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hedon8i F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s6pgabt9io52p));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(131));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljdnrgbsps94k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ij4da0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ij4da0d F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sha7302s2fme2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvonunpuh0kn8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ij4da0d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ij4da0d F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sha7302s2fme2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvonunpuh0kn8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nvg3me5(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_nvg3me5 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdvrfjnpjiquk));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljqhtbatb6393), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nvg3me5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_nvg3me5 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdvrfjnpjiquk));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(19));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljqhtbatb6393), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u5g4crs(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_u5g4crs F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2u7kalhku9i5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(151));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0fpifsdum8e8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u5g4crs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_u5g4crs F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2u7kalhku9i5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(151));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0fpifsdum8e8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hex_euih242(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_hex_euih242 F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r4; bool o5 = __builtin_mul_overflow(t3, ((uint64_t)2ULL), &r4);
    if (o5) gm_trap("integer overflow in `*`", gm_srcfjrpo4i6b0at, 23, 90);
    uint64_t t6 = r4;
    gm_b16_8 t7 = gm_f_make_2ip78bj((void *)NULL, cx, NULL, t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k62l5unvg3b)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = gm_f_encode_5vdm6fh(t2, t7, ((uint8_t)0));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hex_euih242_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_hex_euih242 F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r4; bool o5 = __builtin_mul_overflow(t3, ((uint64_t)2ULL), &r4);
    if (o5) gm_trap("integer overflow in `*`", gm_srcfjrpo4i6b0at, 23, 90);
    uint64_t t6 = r4;
    gm_b16_8 t7 = gm_f_make_2ip78bj_sso7d0d((void *)NULL, cx, NULL, t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k62l5unvg3b)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = gm_f_encode_5vdm6fh(t2, t7, ((uint8_t)0));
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
inline __attribute__((aligned(4))) void gm_f_init_s32ien0(void *gm_out) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_init_s32ien0 F;
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tg8e8rhc3qio9 t2;
    GM_ST(uint32_t, ((uint8_t *)&t2 + 0), ((uint32_t)1779033703ULL));
    GM_ST(uint32_t, ((uint8_t *)&t2 + 4), ((uint32_t)3144134277ULL));
    GM_ST(uint32_t, ((uint8_t *)&t2 + 8), ((uint32_t)1013904242ULL));
    GM_ST(uint32_t, ((uint8_t *)&t2 + 12), ((uint32_t)2773480762ULL));
    GM_ST(uint32_t, ((uint8_t *)&t2 + 16), ((uint32_t)1359893119ULL));
    GM_ST(uint32_t, ((uint8_t *)&t2 + 20), ((uint32_t)2600822924ULL));
    GM_ST(uint32_t, ((uint8_t *)&t2 + 24), ((uint32_t)528734635ULL));
    GM_ST(uint32_t, ((uint8_t *)&t2 + 28), ((uint32_t)1541459225ULL));
    gm_tsn02dhhitgs4 t3;
    for (size_t i4 = 0; i4 < 64; i4++) GM_ST(uint8_t, (uint8_t *)&t3 + i4 * 1, ((uint8_t)0ULL));
    GM_ST(gm_tg8e8rhc3qio9, ((uint8_t *)&(*(gm_tq14qvifgdvpm *)gm_out) + 0), t2);
    GM_ST(gm_tsn02dhhitgs4, ((uint8_t *)&(*(gm_tq14qvifgdvpm *)gm_out) + 32), t3);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tq14qvifgdvpm *)gm_out) + 96), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tq14qvifgdvpm *)gm_out) + 104), ((uint64_t)0ULL));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_io_message_p7jbrea(gm_toe5fmr3vvf4d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_io_message_p7jbrea F;
    gm_toe5fmr3vvf4d gm_l0; /* e */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toe5fmr3vvf4d t2 = gm_l0;
    gm_b16_8 t3 = gm_f_describe_50denkn(t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_dir_2kkkskr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_dir_2kkkskr F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 35u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    uint8_t t3 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_dir_6sd3mnh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_dir_6sd3mnh F;
    gm_b16_8 gm_l0; /* p */
    gm_t5j14m8ru132p gm_l1; /* info */
    GM_STACK_CHECK(&F, 151u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tih6h4avv5nrb gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_node *pn3 = gm_find(cx, 2126215853);
    if (!pn3) gm_trap("no handler installed for effect `Fs`", gm_srcc2qutubarto1, 237, 13);
    gm_tih6h4avv5nrb t4;
    ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn3->clauses[5])((void *)&t4, pn3->env, pn3->hctx, pn3, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t5) {
        memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l2) + 8), 32);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 8));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)((t7 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)1ULL));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_0k0up67(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_file_0k0up67 F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 35u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    uint8_t t3 = gm_f_is_file_tcuv9rv((void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_tcuv9rv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_file_tcuv9rv F;
    gm_b16_8 gm_l0; /* p */
    gm_t5j14m8ru132p gm_l1; /* info */
    GM_STACK_CHECK(&F, 151u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tih6h4avv5nrb gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_node *pn3 = gm_find(cx, 2126215853);
    if (!pn3) gm_trap("no handler installed for effect `Fs`", gm_srcc2qutubarto1, 242, 13);
    gm_tih6h4avv5nrb t4;
    ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn3->clauses[5])((void *)&t4, pn3->env, pn3->hctx, pn3, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t5) {
        memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l2) + 8), 32);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 8));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)((t7 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)0ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_join_sb1m5es F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_join_sb1m5es F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_list_69se6ht(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_69se6ht F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qncp3l3();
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
inline __attribute__((aligned(4))) void gm_f_list_69se6ht_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_69se6ht F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qncp3l3();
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
inline __attribute__((aligned(4))) void gm_f_list_8nlen85(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_8nlen85 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_gu7qoap();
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
inline __attribute__((aligned(4))) void gm_f_list_8nlen85_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_8nlen85 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_gu7qoap();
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
inline __attribute__((aligned(4))) void gm_f_list_b7l80f8(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_b7l80f8 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vt6lar6();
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
inline __attribute__((aligned(4))) void gm_f_list_b7l80f8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_b7l80f8 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vt6lar6();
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
inline __attribute__((aligned(4))) void gm_f_list_vg4gp98(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vg4gp98 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_n1oc8gq();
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
inline __attribute__((aligned(4))) void gm_f_list_vg4gp98_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vg4gp98 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_n1oc8gq();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1) {
    struct gm_fr_make_2ip78bj F;
    uint64_t gm_l0; /* n */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_b16_8 t3 = gm_f_alloc_slice_o3rkdn6((void *)NULL, cx, NULL, t2, ((uint64_t)1ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1) {
    struct gm_fr_make_2ip78bj F;
    uint64_t gm_l0; /* n */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_b16_8 t3 = gm_f_alloc_slice_o3rkdn6_sso7d0d((void *)NULL, cx, NULL, t2, ((uint64_t)1ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_read_only_a29eok8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_make_read_only_a29eok8 F;
    gm_b16_8 gm_l0; /* root */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = ((gm_closure){GM_PTR_TAG(gm_f_fn_8khn838), NULL, cx});
    gm_b0_1 t4 = gm_f_walk_modes_a6t3e94((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_read_only_a29eok8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_make_read_only_a29eok8 F;
    gm_b16_8 gm_l0; /* root */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = ((gm_closure){GM_PTR_TAG(gm_f_fn_8khn838), NULL, cx});
    gm_b0_1 t4 = gm_f_walk_modes_a6t3e94_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_writable_6uascrq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_make_writable_6uascrq F;
    gm_b16_8 gm_l0; /* root */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = ((gm_closure){GM_PTR_TAG(gm_f_fn_klopsmo), NULL, cx});
    gm_b0_1 t4 = gm_f_walk_modes_a6t3e94((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_writable_6uascrq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_make_writable_6uascrq F;
    gm_b16_8 gm_l0; /* root */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = ((gm_closure){GM_PTR_TAG(gm_f_fn_klopsmo), NULL, cx});
    gm_b0_1 t4 = gm_f_walk_modes_a6t3e94_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_parent_4i83qet(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parent_4i83qet F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_f_parent_lk0iero((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) void gm_f_parent_4i83qet_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parent_4i83qet F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_f_parent_lk0iero_sso7d0d((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_vr08sii(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_vr08sii F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_b16_8 gm_l2; /* x */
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
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
    uint64_t t9 = gm_l1;
    uint64_t x12 = t9;
    uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
    if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
    uint64_t t13 = r10;
    if ((uintptr_t)t13 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t13, t8, gm_srcrgc9bkquf6nr, 148, 10);
    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t7) + (uintptr_t)t13 * 16));
    gm_l2 = t14;
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t16) + 8));
    uint64_t t19 = gm_l1;
    uint64_t x22 = t19;
    uint64_t r20 = (uint64_t)(x22 - ((uint64_t)1ULL)); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t23 = r20;
    uint64_t t24 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t25 = (uintptr_t)t23;
    if (t24 > t25 || t25 > (uintptr_t)t18) gm_trap_slice(t24, t25, t18, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t26 = ((uintptr_t)t23) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t27;
    GM_ST(void *, (uint8_t *)&t27, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(t26));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t27);
    gm_b16_8 t28 = gm_l2;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t28);
    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_af3r83c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_af3r83c F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qncp3l3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ss9nsh7((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_af3r83c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_af3r83c F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qncp3l3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ss9nsh7_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_htd7vjn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_push_htd7vjn F;
    void * gm_l0; /* l */
    gm_t9qkh0rsooc8d gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_n1oc8gq();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_mkqn41e((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t9qkh0rsooc8d t15 = gm_l1;
    GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t13) + (uintptr_t)t14 * 1), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_htd7vjn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_push_htd7vjn F;
    void * gm_l0; /* l */
    gm_t9qkh0rsooc8d gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_n1oc8gq();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_mkqn41e_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t9qkh0rsooc8d t15 = gm_l1;
    GM_ST(gm_t9qkh0rsooc8d, (((uint8_t *)t13) + (uintptr_t)t14 * 1), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_p9io1lk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_p9io1lk F;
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
        gm_b16_8 t9 = gm_f_empty_slice_gu7qoap();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_jobmje4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_p9io1lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_p9io1lk F;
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
        gm_b16_8 t9 = gm_f_empty_slice_gu7qoap();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_jobmje4_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vnejmrp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_vnejmrp F;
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
        gm_b16_8 t9 = gm_f_empty_slice_vt6lar6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7c10m5i((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vnejmrp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_vnejmrp F;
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
        gm_b16_8 t9 = gm_f_empty_slice_vt6lar6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7c10m5i_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_read_message_6p6ba86(gm_toe5fmr3vvf4d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_read_message_6p6ba86 F;
    gm_toe5fmr3vvf4d gm_l0; /* e */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toe5fmr3vvf4d t2 = gm_l0;
    gm_b16_8 t3 = gm_f_describe_50denkn(t2);
    F.ret = t3;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7c10m5i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7c10m5i F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7c10m5i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7c10m5i F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_jobmje4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_jobmje4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_jobmje4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_jobmje4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mkqn41e(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_mkqn41e F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mkqn41e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_mkqn41e F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ss9nsh7(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ss9nsh7 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ss9nsh7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ss9nsh7 F;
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
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_tree_rp98g1s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_remove_tree_rp98g1s F;
    gm_b16_8 gm_l0; /* path */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b0_1 t3 = gm_f_make_writable_6uascrq((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t4 = gm_l0;
    gm_ttln0d0hd70en t5 = gm_f_remove_all_h0k1qkh((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_tree_rp98g1s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_remove_tree_rp98g1s F;
    gm_b16_8 gm_l0; /* path */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b0_1 t3 = gm_f_make_writable_6uascrq_sso7d0d((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t4 = gm_l0;
    gm_ttln0d0hd70en t5 = gm_f_remove_all_h0k1qkh_sso7d0d((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sanitize_modes_mvteloh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_sanitize_modes_mvteloh F;
    gm_b16_8 gm_l0; /* root */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = ((gm_closure){GM_PTR_TAG(gm_f_fn_ic894he), NULL, cx});
    gm_b0_1 t4 = gm_f_walk_modes_a6t3e94((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sanitize_modes_mvteloh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_sanitize_modes_mvteloh F;
    gm_b16_8 gm_l0; /* root */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = ((gm_closure){GM_PTR_TAG(gm_f_fn_ic894he), NULL, cx});
    gm_b0_1 t4 = gm_f_walk_modes_a6t3e94_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_sha256_hex_4vhcm7o(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_sha256_hex_4vhcm7o F;
    gm_b16_8 gm_l0; /* data */
    gm_t7mlrlibdq1ja gm_l1; /* d */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_t7mlrlibdq1ja t3;
    gm_f_sum_ugu720i((void *)&t3, t2);
    gm_l1 = t3;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    uint64_t t5 = ((uintptr_t)((uint64_t)32ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t6;
    GM_ST(void *, (uint8_t *)&t6, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(t5));
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_b16_8 t8 = gm_f_hex_euih242((void *)NULL, cx, NULL, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_sha256_hex_4vhcm7o_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_sha256_hex_4vhcm7o F;
    gm_b16_8 gm_l0; /* data */
    gm_t7mlrlibdq1ja gm_l1; /* d */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_t7mlrlibdq1ja t3;
    gm_f_sum_ugu720i((void *)&t3, t2);
    gm_l1 = t3;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    uint64_t t5 = ((uintptr_t)((uint64_t)32ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t6;
    GM_ST(void *, (uint8_t *)&t6, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(t5));
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_b16_8 t8 = gm_f_hex_euih242_sso7d0d((void *)NULL, cx, NULL, t7);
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
inline __attribute__((aligned(4))) void gm_f_sort_by_5d2ijcl(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_5d2ijcl F;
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
    gm_f_introsort_1bllg4s(t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_stamp_of_li2ggn0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_stamp_of_li2ggn0 F;
    gm_b16_8 gm_l0; /* dir */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_gp81iq6((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_stamp_of_li2ggn0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_stamp_of_li2ggn0 F;
    gm_b16_8 gm_l0; /* dir */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_gp81iq6_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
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
inline __attribute__((aligned(4))) void gm_f_sum_ugu720i(void *gm_out, gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sum_ugu720i F;
    gm_b16_8 gm_l0; /* data */
    GM_STACK_CHECK_SHALLOW(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_tq14qvifgdvpm t2;
        gm_f_init_s32ien0((void *)&t2);
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t4 = gm_l0;
    gm_f_update_pn3fq6a(t3, t4);
    {
        void * t5 = (void *)((uint8_t *)&F.l1);
        gm_f_final_rg5ko3p((void *)&(*(gm_t7mlrlibdq1ja *)gm_out), t5);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_tree_checksum_k6o2imm(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_tree_checksum_k6o2imm F;
    gm_b16_8 gm_l0; /* root */
    gm_tpmdr2hmdhsqr gm_l1; /* whole */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(0));
    gm_tpmdr2hmdhsqr t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_l1 = t3;
    gm_b16_8 t4 = gm_l0;
    void * t5 = (void *)((uint8_t *)&gm_l1);
    uint64_t t6 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_f_scoped_checksum_c8n8p84((void *)&(*(gm_t3ujhu6qph7de *)gm_out), (void *)NULL, cx, NULL, t4, t8);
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
inline __attribute__((aligned(4))) void gm_f_tree_checksum_k6o2imm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_tree_checksum_k6o2imm F;
    gm_b16_8 gm_l0; /* root */
    gm_tpmdr2hmdhsqr gm_l1; /* whole */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(0));
    gm_tpmdr2hmdhsqr t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_l1 = t3;
    gm_b16_8 t4 = gm_l0;
    void * t5 = (void *)((uint8_t *)&gm_l1);
    uint64_t t6 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_f_scoped_checksum_c8n8p84_sso7d0d((void *)&(*(gm_t3ujhu6qph7de *)gm_out), (void *)NULL, cx, NULL, t4, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_walk_modes_a6t3e94(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1) {
    struct gm_fr_walk_modes_a6t3e94 F;
    gm_b16_8 gm_l0; /* root */
    gm_b16_8 gm_l2; /* <tmp> */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_b16_8 t3 = gm_l0;
    gm_closure t4 = F.l1;
    gm_b0_1 t5 = gm_f_apply_mode_u1ufilq((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = gm_l0;
    gm_l2 = t6;
    {
        gm_node wn7 = {.eff = 303541783, .kind = GM_LIT, .clauses = gm_hlih7qr8m3nf, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t10 = gm_l2;
        gm_b0_1 t11 = gm_f_walk_g6a3h3s_s2l7oni((void *)NULL, (&wn7), NULL, t10);
        if (gm_unw.kind) {
            goto gm_ll9;
        }
    }
    goto gm_ls12;
gm_ll9:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we8; }
    goto gm_lad;
gm_ls12:;
gm_lb1:;
we8:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_walk_modes_a6t3e94_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1) {
    struct gm_fr_walk_modes_a6t3e94 F;
    gm_b16_8 gm_l0; /* root */
    gm_b16_8 gm_l2; /* <tmp> */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_b16_8 t3 = gm_l0;
    gm_closure t4 = F.l1;
    gm_b0_1 t5 = gm_f_apply_mode_u1ufilq((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = gm_l0;
    gm_l2 = t6;
    {
        gm_node wn7 = {.eff = 303541783, .kind = GM_LIT, .clauses = gm_hlih7qr8m3nf, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t10 = gm_l2;
        gm_b0_1 t11 = gm_f_walk_g6a3h3s_s2l7oni((void *)NULL, (&wn7), NULL, t10);
        if (gm_unw.kind) {
            goto gm_ll9;
        }
    }
    goto gm_ls12;
gm_ll9:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we8; }
    goto gm_lad;
gm_ls12:;
gm_lb1:;
we8:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_apply_mode_u1ufilq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1) {
    struct gm_fr_apply_mode_u1ufilq F;
    gm_b16_8 gm_l0; /* path */
    gm_closure gm_l1; /* adjust */
    gm_t5j14m8ru132p gm_l2; /* info */
    GM_STACK_CHECK(&F, 269u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tih6h4avv5nrb gm_l3;
    gm_b16_8 t2 = gm_l0;
    gm_node *pn3 = gm_find(cx, 2126215853);
    if (!pn3) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 417, 13);
    gm_tih6h4avv5nrb t4;
    ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn3->clauses[13])((void *)&t4, pn3->env, pn3->hctx, pn3, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t5) {
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)&gm_l3) + 8), 32);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 8));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)((t7 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)2ULL));
    if (t8) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t10 = gm_l0;
    gm_closure t11 = gm_l1;
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 24));
    gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 8));
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&t13) + 0));
    uint8_t t15 = (uint8_t)((t14 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t16;
    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)1ULL));
    gm_closure t17 = t11;
    gm_node *ccx18 = t17.cx;
    void * t19 = t17.code;
    uint32_t t20;
    if (GM_PTR_TAGGED(t19)) {
        t20 = ((uint32_t (*)(uint32_t, uint8_t))GM_PTR_UNTAG(t19))(t12, t15);
    } else {
        t20 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t, uint8_t))t19)(t17.env, ccx18, NULL, t12, t15);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_node *pn21 = gm_find(cx, 2126215853);
    if (!pn21) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 419, 9);
    gm_ttln0d0hd70en t22;
    t22 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_b16_8, uint32_t))pn21->clauses[20])(pn21->env, pn21->hctx, pn21, t10, t20);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_archive_dir_srvvp3g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_archive_dir_srvvp3g F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* url */
    gm_b16_8 gm_l2; /* sha */
    GM_STACK_CHECK(&F, 281u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t gm_l3;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sa2h9vonan0ma));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b16_8 t5 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = gm_l1;
    gm_b16_8 t7 = gm_f_repo_dir_name_6927pg7((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = GM_LD(void *, ((uint8_t *)&gm_l2));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t12 = (t11 < ((uint64_t)16ULL));
    if (t12) {
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_l3 = t13;
    } else {
        gm_l3 = ((uint64_t)16ULL);
    }
    uint64_t t14 = gm_l3;
    uint64_t t15 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t16 = (uintptr_t)t14;
    if (t15 > t16 || t16 > (uintptr_t)t10) gm_trap_slice(t15, t16, t10, gm_srcbq9k9kvdokbf, 58, 57);
    uint64_t t17 = ((uintptr_t)t14) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t18;
    GM_ST(void *, (uint8_t *)&t18, (void *)(((uint8_t *)t9 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(t17));
    gm_b16_8 t19 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t8, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t19;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_archive_dir_srvvp3g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_archive_dir_srvvp3g F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* url */
    gm_b16_8 gm_l2; /* sha */
    GM_STACK_CHECK(&F, 281u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t gm_l3;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sa2h9vonan0ma));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b16_8 t5 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = gm_l1;
    gm_b16_8 t7 = gm_f_repo_dir_name_6927pg7_sso7d0d((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = GM_LD(void *, ((uint8_t *)&gm_l2));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t12 = (t11 < ((uint64_t)16ULL));
    if (t12) {
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_l3 = t13;
    } else {
        gm_l3 = ((uint64_t)16ULL);
    }
    uint64_t t14 = gm_l3;
    uint64_t t15 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t16 = (uintptr_t)t14;
    if (t15 > t16 || t16 > (uintptr_t)t10) gm_trap_slice(t15, t16, t10, gm_srcbq9k9kvdokbf, 58, 57);
    uint64_t t17 = ((uintptr_t)t14) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t18;
    GM_ST(void *, (uint8_t *)&t18, (void *)(((uint8_t *)t9 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(t17));
    gm_b16_8 t19 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t8, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t19;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_check_link_chains_sttldqn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_check_link_chains_sttldqn F;
    gm_b16_8 gm_l0; /* entries */
    gm_b16_8 gm_l1; /* scopes */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_b16_8 gm_l5; /* target */
    gm_b16_8 gm_l7; /* <tmp> */
    uint32_t gm_l8; /* hops */
    GM_STACK_CHECK(&F, 516u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l9;
    gm_b16_8 t8 = gm_l0;
    gm_l2 = t8;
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
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t15 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t13) + (uintptr_t)t15 * 56), 56);
                        }
                        uint8_t t16 = (uint8_t)(((((uint8_t *)&F.l4) + 32))[16] != 0);
                        if (t16) {
                            gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 32));
                            gm_l5 = t17;
                        } else {
                            goto gm_lb3;
                        }
                        {
                            gm_trqfvmjtt4sij t18;
                            gm_f_list_epvducg((void *)&t18, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll9;
                            }
                            F.l6 = t18;
                        }
                        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                        gm_l7 = t19;
                        {
                            gm_node wn20 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl7rod30noq3, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
                            gm_b16_8 t23 = gm_l7;
                            gm_b16_8 t24;
                            GM_ST(void *, (uint8_t *)&t24, (void *)(gm_st3ja0nqi37bv));
                            GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(1));
                            gm_b0_1 t25 = gm_f_split_obtinjv_s9b9o79((void *)NULL, (&wn20), NULL, t23, t24);
                            if (gm_unw.kind) {
                                goto gm_ll22;
                            }
                        }
                        goto gm_ls26;
gm_ll22:;
                        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
                        gm_unw.kind = GM_NONE; goto we21; }
                        goto gm_ll9;
gm_ls26:;
gm_lb6:;
we21:;
                        {
                            void * t27 = (void *)((uint8_t *)&F.l6);
                            gm_th2lqbo77pvsc t28;
                            gm_f_pop_vr08sii((void *)&t28, t27);
                        }
                        gm_l8 = ((uint32_t)0ULL);
                        void * t29 = (void *)((uint8_t *)&F.l6);
                        gm_b16_8 t30 = gm_l5;
                        gm_b16_8 t31 = gm_l0;
                        gm_b16_8 t32 = gm_l1;
                        void * t33 = (void *)((uint8_t *)&gm_l8);
                        uint8_t t34 = gm_f_resolve_within_c8j2tbk((void *)NULL, cx, NULL, t29, t30, t31, t32, t33);
                        if (gm_unw.kind) {
                            goto gm_ll9;
                        }
                        uint8_t t35 = (uint8_t)!t34;
                        if (t35) {
                            gm_l9 = ((uint8_t)1);
                        } else {
                            gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                            gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
                            gm_b16_8 t38 = gm_l1;
                            uint8_t t39 = gm_f_inside_scope_9629nbr(t37, t38);
                            uint8_t t40 = (uint8_t)!t39;
                            gm_l9 = t40;
                        }
                        uint8_t t41 = gm_l9;
                        if (t41) {
                            gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                            gm_b16_8 t43 = gm_l5;
                            gm_t6j6smj7qoctu t44;
                            GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t42);
                            GM_ST(gm_b16_8, ((uint8_t *)&t44 + 16), t43);
                            gm_b16_8 t45 = gm_f_format_u5g4crs((void *)NULL, cx, NULL, &t44);
                            if (gm_unw.kind) {
                                goto gm_ll9;
                            }
                            gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t46);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 285, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t47 = gm_l3;
            uint64_t t48 = (uint64_t)((uint64_t)t47 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t48;
        }
    }
    goto gm_ls49;
gm_ll9:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls49:;
gm_lb1:;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_check_link_chains_sttldqn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_check_link_chains_sttldqn F;
    gm_b16_8 gm_l0; /* entries */
    gm_b16_8 gm_l1; /* scopes */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_b16_8 gm_l5; /* target */
    gm_b16_8 gm_l7; /* <tmp> */
    uint32_t gm_l8; /* hops */
    GM_STACK_CHECK(&F, 516u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l9;
    gm_b16_8 t8 = gm_l0;
    gm_l2 = t8;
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
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t15 = gm_l3;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l4), (((uint8_t *)t13) + (uintptr_t)t15 * 56), 56);
                        }
                        uint8_t t16 = (uint8_t)(((((uint8_t *)&F.l4) + 32))[16] != 0);
                        if (t16) {
                            gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 32));
                            gm_l5 = t17;
                        } else {
                            goto gm_lb3;
                        }
                        {
                            gm_trqfvmjtt4sij t18;
                            gm_f_list_epvducg_sso7d0d((void *)&t18, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll9;
                            }
                            F.l6 = t18;
                        }
                        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                        gm_l7 = t19;
                        {
                            gm_node wn20 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl7rod30noq3_sso7d0d, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
                            gm_b16_8 t23 = gm_l7;
                            gm_b16_8 t24;
                            GM_ST(void *, (uint8_t *)&t24, (void *)(gm_st3ja0nqi37bv));
                            GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(1));
                            gm_b0_1 t25 = gm_f_split_obtinjv_svuon5p((void *)NULL, (&wn20), NULL, t23, t24);
                            if (gm_unw.kind) {
                                goto gm_ll22;
                            }
                        }
                        goto gm_ls26;
gm_ll22:;
                        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
                        gm_unw.kind = GM_NONE; goto we21; }
                        goto gm_ll9;
gm_ls26:;
gm_lb6:;
we21:;
                        {
                            void * t27 = (void *)((uint8_t *)&F.l6);
                            gm_th2lqbo77pvsc t28;
                            gm_f_pop_vr08sii((void *)&t28, t27);
                        }
                        gm_l8 = ((uint32_t)0ULL);
                        void * t29 = (void *)((uint8_t *)&F.l6);
                        gm_b16_8 t30 = gm_l5;
                        gm_b16_8 t31 = gm_l0;
                        gm_b16_8 t32 = gm_l1;
                        void * t33 = (void *)((uint8_t *)&gm_l8);
                        uint8_t t34 = gm_f_resolve_within_c8j2tbk_sso7d0d((void *)NULL, cx, NULL, t29, t30, t31, t32, t33);
                        if (gm_unw.kind) {
                            goto gm_ll9;
                        }
                        uint8_t t35 = (uint8_t)!t34;
                        if (t35) {
                            gm_l9 = ((uint8_t)1);
                        } else {
                            gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                            gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
                            gm_b16_8 t38 = gm_l1;
                            uint8_t t39 = gm_f_inside_scope_9629nbr(t37, t38);
                            uint8_t t40 = (uint8_t)!t39;
                            gm_l9 = t40;
                        }
                        uint8_t t41 = gm_l9;
                        if (t41) {
                            gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                            gm_b16_8 t43 = gm_l5;
                            gm_t6j6smj7qoctu t44;
                            GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t42);
                            GM_ST(gm_b16_8, ((uint8_t *)&t44 + 16), t43);
                            gm_b16_8 t45 = gm_f_format_u5g4crs_sso7d0d((void *)NULL, cx, NULL, &t44);
                            if (gm_unw.kind) {
                                goto gm_ll9;
                            }
                            gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t46);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 285, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t47 = gm_l3;
            uint64_t t48 = (uint64_t)((uint64_t)t47 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t48;
        }
    }
    goto gm_ls49;
gm_ll9:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls49:;
gm_lb1:;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_check_link_glakqpq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_check_link_glakqpq F;
    gm_b16_8 gm_l0; /* rel */
    gm_b16_8 gm_l1; /* target */
    gm_b16_8 gm_l2; /* outside */
    gm_b16_8 gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* c */
    GM_STACK_CHECK(&F, 564u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij gm_l8;
    {
        gm_b16_8 t8 = gm_l0;
        gm_b16_8 t9 = gm_l1;
        gm_t6j6smj7qoctu t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 16), t9);
        gm_b16_8 t11 = gm_f_format_hedon8i((void *)NULL, cx, NULL, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t11;
    }
    gm_b16_8 t12 = gm_l1;
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_st3ja0nqi37bv));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(1));
    uint8_t t14 = gm_f_starts_with_6vvt01e(t12, t13);
    if (t14) {
        gm_b16_8 t15 = gm_l2;
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t16);
        goto gm_fdone;
    }
    F.l3 = ((uint64_t)0ULL);
    gm_b16_8 t17 = gm_l0;
    gm_l4 = t17;
    {
        gm_node wn18 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl8de5ej964s, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t21 = gm_l4;
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_st3ja0nqi37bv));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(1));
        gm_b0_1 t23 = gm_f_split_obtinjv_sg7v5gm((void *)NULL, (&wn18), NULL, t21, t22);
    }
gm_lb1:;
we19:;
    uint64_t t24 = F.l3;
    uint64_t x27 = t24;
    uint64_t r25 = (uint64_t)(x27 - ((uint64_t)1ULL)); bool o26 = r25 > x27;
    if (o26) gm_trap("integer overflow in `-`", gm_srcbq9k9kvdokbf, 267, 5);
    uint64_t t28 = r25;
    F.l3 = t28;
    {
        gm_b16_8 t29 = gm_l1;
        gm_f_path_names_j9i34l1((void *)&gm_l8, (void *)NULL, cx, NULL, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
    gm_l5 = t30;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t32 = gm_l6;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb2;
            }
            {
                void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t37 = gm_l6;
                {
                    {
                        gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t35) + (uintptr_t)t37 * 16));
                        gm_l7 = t38;
                        gm_b16_8 t39 = gm_l7;
                        gm_b16_8 t40;
                        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_snenkhfev166s));
                        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(2));
                        uint8_t t41 = (gm_eq0iqiubfm7e(((uint8_t *)&t39), ((uint8_t *)&t40)));
                        if (t41) {
                            uint64_t t42 = F.l3;
                            uint8_t t43 = ((t42 == ((uint64_t)0ULL)));
                            if (t43) {
                                gm_b16_8 t44 = gm_l2;
                                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t45);
                                goto gm_fdone;
                            }
                            uint64_t t46 = F.l3;
                            uint64_t x49 = t46;
                            uint64_t r47 = (uint64_t)(x49 - ((uint64_t)1ULL)); bool o48 = r47 > x49;
                            if (o48) gm_trap("integer overflow in `-`", gm_srcbq9k9kvdokbf, 271, 13);
                            uint64_t t50 = r47;
                            F.l3 = t50;
                        } else {
                            uint64_t t51 = F.l3;
                            uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                            if (o53) gm_trap("integer overflow in `+`", gm_srcbq9k9kvdokbf, 273, 13);
                            uint64_t t54 = r52;
                            F.l3 = t54;
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 268, 5);
                }
gm_lb5:;
            }
gm_lb4:;
            uint64_t t55 = gm_l6;
            uint64_t t56 = (uint64_t)((uint64_t)t55 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t56;
        }
    }
gm_lb2:;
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
inline __attribute__((aligned(4))) void gm_f_check_link_glakqpq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_check_link_glakqpq F;
    gm_b16_8 gm_l0; /* rel */
    gm_b16_8 gm_l1; /* target */
    gm_b16_8 gm_l2; /* outside */
    gm_b16_8 gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* c */
    GM_STACK_CHECK(&F, 564u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij gm_l8;
    {
        gm_b16_8 t8 = gm_l0;
        gm_b16_8 t9 = gm_l1;
        gm_t6j6smj7qoctu t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 16), t9);
        gm_b16_8 t11 = gm_f_format_hedon8i_sso7d0d((void *)NULL, cx, NULL, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t11;
    }
    gm_b16_8 t12 = gm_l1;
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_st3ja0nqi37bv));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(1));
    uint8_t t14 = gm_f_starts_with_6vvt01e(t12, t13);
    if (t14) {
        gm_b16_8 t15 = gm_l2;
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t16);
        goto gm_fdone;
    }
    F.l3 = ((uint64_t)0ULL);
    gm_b16_8 t17 = gm_l0;
    gm_l4 = t17;
    {
        gm_node wn18 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl8de5ej964s, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t21 = gm_l4;
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_st3ja0nqi37bv));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(1));
        gm_b0_1 t23 = gm_f_split_obtinjv_sg7v5gm((void *)NULL, (&wn18), NULL, t21, t22);
    }
gm_lb1:;
we19:;
    uint64_t t24 = F.l3;
    uint64_t x27 = t24;
    uint64_t r25 = (uint64_t)(x27 - ((uint64_t)1ULL)); bool o26 = r25 > x27;
    if (o26) gm_trap("integer overflow in `-`", gm_srcbq9k9kvdokbf, 267, 5);
    uint64_t t28 = r25;
    F.l3 = t28;
    {
        gm_b16_8 t29 = gm_l1;
        gm_f_path_names_j9i34l1_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
    gm_l5 = t30;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t32 = gm_l6;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb2;
            }
            {
                void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t37 = gm_l6;
                {
                    {
                        gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t35) + (uintptr_t)t37 * 16));
                        gm_l7 = t38;
                        gm_b16_8 t39 = gm_l7;
                        gm_b16_8 t40;
                        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_snenkhfev166s));
                        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(2));
                        uint8_t t41 = (gm_eq0iqiubfm7e(((uint8_t *)&t39), ((uint8_t *)&t40)));
                        if (t41) {
                            uint64_t t42 = F.l3;
                            uint8_t t43 = ((t42 == ((uint64_t)0ULL)));
                            if (t43) {
                                gm_b16_8 t44 = gm_l2;
                                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t45);
                                goto gm_fdone;
                            }
                            uint64_t t46 = F.l3;
                            uint64_t x49 = t46;
                            uint64_t r47 = (uint64_t)(x49 - ((uint64_t)1ULL)); bool o48 = r47 > x49;
                            if (o48) gm_trap("integer overflow in `-`", gm_srcbq9k9kvdokbf, 271, 13);
                            uint64_t t50 = r47;
                            F.l3 = t50;
                        } else {
                            uint64_t t51 = F.l3;
                            uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                            if (o53) gm_trap("integer overflow in `+`", gm_srcbq9k9kvdokbf, 273, 13);
                            uint64_t t54 = r52;
                            F.l3 = t54;
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 268, 5);
                }
gm_lb5:;
            }
gm_lb4:;
            uint64_t t55 = gm_l6;
            uint64_t t56 = (uint64_t)((uint64_t)t55 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t56;
        }
    }
gm_lb2:;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_checkout_dir_mvijcuu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_checkout_dir_mvijcuu F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* url */
    gm_b16_8 gm_l2; /* rev */
    GM_STACK_CHECK(&F, 281u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t gm_l3;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_spkgb882eim6u));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_b16_8 t5 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = gm_l1;
    gm_b16_8 t7 = gm_f_repo_dir_name_6927pg7((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = GM_LD(void *, ((uint8_t *)&gm_l2));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t12 = (t11 < ((uint64_t)12ULL));
    if (t12) {
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_l3 = t13;
    } else {
        gm_l3 = ((uint64_t)12ULL);
    }
    uint64_t t14 = gm_l3;
    uint64_t t15 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t16 = (uintptr_t)t14;
    if (t15 > t16 || t16 > (uintptr_t)t10) gm_trap_slice(t15, t16, t10, gm_srcbq9k9kvdokbf, 62, 63);
    uint64_t t17 = ((uintptr_t)t14) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t18;
    GM_ST(void *, (uint8_t *)&t18, (void *)(((uint8_t *)t9 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(t17));
    gm_b16_8 t19 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t8, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t19;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_checkout_dir_mvijcuu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_checkout_dir_mvijcuu F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* url */
    gm_b16_8 gm_l2; /* rev */
    GM_STACK_CHECK(&F, 281u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t gm_l3;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_spkgb882eim6u));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_b16_8 t5 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = gm_l1;
    gm_b16_8 t7 = gm_f_repo_dir_name_6927pg7_sso7d0d((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = GM_LD(void *, ((uint8_t *)&gm_l2));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t12 = (t11 < ((uint64_t)12ULL));
    if (t12) {
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_l3 = t13;
    } else {
        gm_l3 = ((uint64_t)12ULL);
    }
    uint64_t t14 = gm_l3;
    uint64_t t15 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t16 = (uintptr_t)t14;
    if (t15 > t16 || t16 > (uintptr_t)t10) gm_trap_slice(t15, t16, t10, gm_srcbq9k9kvdokbf, 62, 63);
    uint64_t t17 = ((uintptr_t)t14) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t18;
    GM_ST(void *, (uint8_t *)&t18, (void *)(((uint8_t *)t9 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(t17));
    gm_b16_8 t19 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t8, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t19;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_checkout_j42th18(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_checkout_j42th18 F;
    gm_b16_8 gm_l0; /* db */
    gm_b16_8 gm_l1; /* rev */
    gm_b16_8 gm_l2; /* dest */
    gm_b16_8 gm_l3; /* parent_dir */
    gm_b16_8 gm_l4; /* tmp */
    gm_b16_8 gm_l5; /* index */
    gm_toe5fmr3vvf4d gm_l6; /* e */
    gm_tpmdr2hmdhsqr gm_l8; /* env */
    gm_t3ujhu6qph7de gm_l9; /* res */
    gm_b16_8 gm_l10; /* e */
    gm_toe5fmr3vvf4d gm_l11; /* e */
    GM_STACK_CHECK(&F, 1471u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l12;
    gm_tl572d7579hns gm_l13;
    gm_ttln0d0hd70en gm_l14;
    uint8_t gm_l15;
    gm_b16_8 gm_l16;
    gm_ttln0d0hd70en gm_l17;
    gm_b16_8 t5 = gm_l2;
    uint8_t t6 = gm_f_is_dir_2kkkskr((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t6) {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        gm_b16_8 t7 = gm_l2;
        gm_f_parent_4i83qet((void *)&gm_l12, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
    if (t8) {
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
        gm_l3 = t9;
    } else {
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sgetvvdiqkhsm));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(17));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t10);
        goto gm_fdone;
    }
    {
        gm_b16_8 t11 = gm_l3;
        gm_f_make_dirs_gbp8nfr((void *)&gm_l13, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
    if (t12) {
    } else {
        gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l13) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t13);
        goto gm_fdone;
    }
    gm_b16_8 t14 = gm_l3;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_s41sdeqq056ae));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(8));
    gm_b16_8 t16 = gm_f_private_name_83ij38e((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t16;
    gm_b16_8 t17 = gm_l4;
    gm_tnpifv20irnph t18;
    GM_ST(gm_b16_8, ((uint8_t *)&t18 + 0), t17);
    gm_b16_8 t19 = gm_f_format_dr7jgt6((void *)NULL, cx, NULL, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t19;
    gm_b16_8 t20 = gm_l4;
    gm_node *pn21 = gm_find(cx, 2126215853);
    if (!pn21) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 186, 5);
    gm_ttln0d0hd70en t22;
    t22 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_b16_8))pn21->clauses[8])(pn21->env, pn21->hctx, pn21, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t22;
    uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
    if (t23) {
    } else {
        gm_toe5fmr3vvf4d t24 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l14) + 4));
        gm_l6 = t24;
        {
            gm_b16_8 t25 = gm_l4;
            gm_toe5fmr3vvf4d t26 = gm_l6;
            gm_b16_8 t27 = gm_f_io_message_p7jbrea(t26);
            gm_t6j6smj7qoctu t28;
            GM_ST(gm_b16_8, ((uint8_t *)&t28 + 0), t25);
            GM_ST(gm_b16_8, ((uint8_t *)&t28 + 16), t27);
            gm_b16_8 t29 = gm_f_format_5uun4vl((void *)NULL, cx, NULL, &t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t30);
            goto gm_fdone;
        }
    }
    {
        gm_b16_8 t31;
        GM_ST(void *, (uint8_t *)&t31, (void *)(gm_s4vd6e3mkiiso));
        GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(2));
        gm_b16_8 t32;
        GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s615gqen9ca7q));
        GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(15));
        gm_b16_8 t33;
        GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s6kdp6nkaj7o9));
        GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(11));
        gm_b16_8 t34 = gm_l4;
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_s41sdeqq056ae));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(8));
        gm_b16_8 t36;
        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sr899jbhl9noj));
        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(2));
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_sffd375a90o1u));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(2));
        gm_b16_8 t38 = gm_l1;
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_s9pknf9g05okt));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(2));
        gm_b16_8 t40;
        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sl3q52ep6aa53));
        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(1));
        gm_thr4tus9rimig t41;
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 16), t32);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 32), t33);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 48), t34);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 64), t35);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 80), t36);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 96), t37);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 112), t38);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 128), t39);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 144), t40);
        F.l7 = t41;
    }
    gm_b16_8 t42 = gm_l5;
    gm_tnpifv20irnph t43;
    GM_ST(gm_b16_8, ((uint8_t *)&t43 + 0), t42);
    gm_b16_8 t44 = gm_f_format_ij4da0d((void *)NULL, cx, NULL, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
    gm_tpmdr2hmdhsqr t46;
    GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t45);
    gm_l8 = t46;
    {
        gm_b16_8 t47 = gm_l0;
        gm_th2lqbo77pvsc t48;
        GM_ST(uint8_t, (uint8_t *)&t48 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t48 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t48 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t48), t47);
        ((uint8_t *)&t48)[16] = 1;
        void * t49 = (void *)((uint8_t *)&F.l7);
        uint64_t t50 = ((uintptr_t)((uint64_t)10ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t51;
        GM_ST(void *, (uint8_t *)&t51, (void *)(((uint8_t *)t49 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(t50));
        gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
        void * t53 = (void *)((uint8_t *)&gm_l8);
        uint64_t t54 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t55;
        GM_ST(void *, (uint8_t *)&t55, (void *)(((uint8_t *)t53 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(t54));
        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
        gm_f_git_uu8ibkt((void *)&gm_l9, (void *)NULL, cx, NULL, &t48, t52, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t57 = gm_l5;
    gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
    gm_ttln0d0hd70en t59 = gm_f_remove_all_h0k1qkh((void *)NULL, cx, NULL, t58);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t60 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
            if (t60) {
                goto gm_lb2;
            }
            gm_l15 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l15 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 191, 8);
    }
gm_lb1:;
    uint8_t t61 = gm_l15;
    if (t61) {
        gm_b16_8 t62 = gm_l4;
        gm_ttln0d0hd70en t63 = gm_f_remove_all_h0k1qkh((void *)NULL, cx, NULL, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t64 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
        if (t64) {
            gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
            gm_l16 = t65;
        } else {
            gm_b16_8 t66 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
            gm_l10 = t66;
            gm_b16_8 t67 = gm_l10;
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t67);
            goto gm_fdone;
        }
        gm_b16_8 t68 = gm_l16;
    }
    gm_b16_8 t69 = gm_l4;
    gm_b16_8 t70 = gm_l2;
    gm_node *pn71 = gm_find(cx, 2126215853);
    if (!pn71) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 195, 5);
    gm_ttln0d0hd70en t72;
    t72 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_b16_8, gm_b16_8))pn71->clauses[7])(pn71->env, pn71->hctx, pn71, t69, t70);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l17 = t72;
    uint8_t t73 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
    if (t73) {
    } else {
        gm_toe5fmr3vvf4d t74 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l17) + 4));
        gm_l11 = t74;
        gm_b16_8 t75 = gm_l4;
        gm_ttln0d0hd70en t76 = gm_f_remove_all_h0k1qkh((void *)NULL, cx, NULL, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t77 = gm_l2;
        uint8_t t78 = gm_f_is_dir_2kkkskr((void *)NULL, cx, NULL, t77);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t79 = (uint8_t)!t78;
        if (t79) {
            gm_b16_8 t80 = gm_l2;
            gm_toe5fmr3vvf4d t81 = gm_l11;
            gm_b16_8 t82 = gm_f_io_message_p7jbrea(t81);
            gm_t6j6smj7qoctu t83;
            GM_ST(gm_b16_8, ((uint8_t *)&t83 + 0), t80);
            GM_ST(gm_b16_8, ((uint8_t *)&t83 + 16), t82);
            gm_b16_8 t84 = gm_f_format_5uun4vl((void *)NULL, cx, NULL, &t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t85);
            goto gm_fdone;
        }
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
__attribute__((aligned(4))) void gm_f_checkout_j42th18_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_checkout_j42th18 F;
    gm_b16_8 gm_l0; /* db */
    gm_b16_8 gm_l1; /* rev */
    gm_b16_8 gm_l2; /* dest */
    gm_b16_8 gm_l3; /* parent_dir */
    gm_b16_8 gm_l4; /* tmp */
    gm_b16_8 gm_l5; /* index */
    gm_toe5fmr3vvf4d gm_l6; /* e */
    gm_tpmdr2hmdhsqr gm_l8; /* env */
    gm_t3ujhu6qph7de gm_l9; /* res */
    gm_b16_8 gm_l10; /* e */
    gm_toe5fmr3vvf4d gm_l11; /* e */
    GM_STACK_CHECK(&F, 1471u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l12;
    gm_tl572d7579hns gm_l13;
    gm_ttln0d0hd70en gm_l14;
    uint8_t gm_l15;
    gm_b16_8 gm_l16;
    gm_ttln0d0hd70en gm_l17;
    gm_b16_8 t5 = gm_l2;
    uint8_t t6 = gm_f_is_dir_2kkkskr((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t6) {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        gm_b16_8 t7 = gm_l2;
        gm_f_parent_4i83qet_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
    if (t8) {
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
        gm_l3 = t9;
    } else {
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sgetvvdiqkhsm));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(17));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t10);
        goto gm_fdone;
    }
    {
        gm_b16_8 t11 = gm_l3;
        gm_f_make_dirs_gbp8nfr_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
    if (t12) {
    } else {
        gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l13) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t13);
        goto gm_fdone;
    }
    gm_b16_8 t14 = gm_l3;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_s41sdeqq056ae));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(8));
    gm_b16_8 t16 = gm_f_private_name_83ij38e_sso7d0d((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t16;
    gm_b16_8 t17 = gm_l4;
    gm_tnpifv20irnph t18;
    GM_ST(gm_b16_8, ((uint8_t *)&t18 + 0), t17);
    gm_b16_8 t19 = gm_f_format_dr7jgt6_sso7d0d((void *)NULL, cx, NULL, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t19;
    gm_b16_8 t20 = gm_l4;
    gm_node *pn21 = gm_find(cx, 2126215853);
    if (!pn21) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 186, 5);
    gm_ttln0d0hd70en t22;
    t22 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_b16_8))pn21->clauses[8])(pn21->env, pn21->hctx, pn21, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t22;
    uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
    if (t23) {
    } else {
        gm_toe5fmr3vvf4d t24 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l14) + 4));
        gm_l6 = t24;
        {
            gm_b16_8 t25 = gm_l4;
            gm_toe5fmr3vvf4d t26 = gm_l6;
            gm_b16_8 t27 = gm_f_io_message_p7jbrea(t26);
            gm_t6j6smj7qoctu t28;
            GM_ST(gm_b16_8, ((uint8_t *)&t28 + 0), t25);
            GM_ST(gm_b16_8, ((uint8_t *)&t28 + 16), t27);
            gm_b16_8 t29 = gm_f_format_5uun4vl_sso7d0d((void *)NULL, cx, NULL, &t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t30);
            goto gm_fdone;
        }
    }
    {
        gm_b16_8 t31;
        GM_ST(void *, (uint8_t *)&t31, (void *)(gm_s4vd6e3mkiiso));
        GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(2));
        gm_b16_8 t32;
        GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s615gqen9ca7q));
        GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(15));
        gm_b16_8 t33;
        GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s6kdp6nkaj7o9));
        GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(11));
        gm_b16_8 t34 = gm_l4;
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_s41sdeqq056ae));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(8));
        gm_b16_8 t36;
        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sr899jbhl9noj));
        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(2));
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_sffd375a90o1u));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(2));
        gm_b16_8 t38 = gm_l1;
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_s9pknf9g05okt));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(2));
        gm_b16_8 t40;
        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sl3q52ep6aa53));
        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(1));
        gm_thr4tus9rimig t41;
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 16), t32);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 32), t33);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 48), t34);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 64), t35);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 80), t36);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 96), t37);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 112), t38);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 128), t39);
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 144), t40);
        F.l7 = t41;
    }
    gm_b16_8 t42 = gm_l5;
    gm_tnpifv20irnph t43;
    GM_ST(gm_b16_8, ((uint8_t *)&t43 + 0), t42);
    gm_b16_8 t44 = gm_f_format_ij4da0d_sso7d0d((void *)NULL, cx, NULL, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
    gm_tpmdr2hmdhsqr t46;
    GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t45);
    gm_l8 = t46;
    {
        gm_b16_8 t47 = gm_l0;
        gm_th2lqbo77pvsc t48;
        GM_ST(uint8_t, (uint8_t *)&t48 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t48 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t48 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t48), t47);
        ((uint8_t *)&t48)[16] = 1;
        void * t49 = (void *)((uint8_t *)&F.l7);
        uint64_t t50 = ((uintptr_t)((uint64_t)10ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t51;
        GM_ST(void *, (uint8_t *)&t51, (void *)(((uint8_t *)t49 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(t50));
        gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
        void * t53 = (void *)((uint8_t *)&gm_l8);
        uint64_t t54 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t55;
        GM_ST(void *, (uint8_t *)&t55, (void *)(((uint8_t *)t53 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(t54));
        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
        gm_f_git_uu8ibkt_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, &t48, t52, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t57 = gm_l5;
    gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
    gm_ttln0d0hd70en t59 = gm_f_remove_all_h0k1qkh_sso7d0d((void *)NULL, cx, NULL, t58);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t60 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
            if (t60) {
                goto gm_lb2;
            }
            gm_l15 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l15 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 191, 8);
    }
gm_lb1:;
    uint8_t t61 = gm_l15;
    if (t61) {
        gm_b16_8 t62 = gm_l4;
        gm_ttln0d0hd70en t63 = gm_f_remove_all_h0k1qkh_sso7d0d((void *)NULL, cx, NULL, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t64 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
        if (t64) {
            gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
            gm_l16 = t65;
        } else {
            gm_b16_8 t66 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
            gm_l10 = t66;
            gm_b16_8 t67 = gm_l10;
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t67);
            goto gm_fdone;
        }
        gm_b16_8 t68 = gm_l16;
    }
    gm_b16_8 t69 = gm_l4;
    gm_b16_8 t70 = gm_l2;
    gm_node *pn71 = gm_find(cx, 2126215853);
    if (!pn71) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 195, 5);
    gm_ttln0d0hd70en t72;
    t72 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_b16_8, gm_b16_8))pn71->clauses[7])(pn71->env, pn71->hctx, pn71, t69, t70);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l17 = t72;
    uint8_t t73 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
    if (t73) {
    } else {
        gm_toe5fmr3vvf4d t74 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l17) + 4));
        gm_l11 = t74;
        gm_b16_8 t75 = gm_l4;
        gm_ttln0d0hd70en t76 = gm_f_remove_all_h0k1qkh_sso7d0d((void *)NULL, cx, NULL, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t77 = gm_l2;
        uint8_t t78 = gm_f_is_dir_2kkkskr((void *)NULL, cx, NULL, t77);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t79 = (uint8_t)!t78;
        if (t79) {
            gm_b16_8 t80 = gm_l2;
            gm_toe5fmr3vvf4d t81 = gm_l11;
            gm_b16_8 t82 = gm_f_io_message_p7jbrea(t81);
            gm_t6j6smj7qoctu t83;
            GM_ST(gm_b16_8, ((uint8_t *)&t83 + 0), t80);
            GM_ST(gm_b16_8, ((uint8_t *)&t83 + 16), t82);
            gm_b16_8 t84 = gm_f_format_5uun4vl_sso7d0d((void *)NULL, cx, NULL, &t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t85);
            goto gm_fdone;
        }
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
__attribute__((aligned(4))) void gm_f_collect_entries_al4dgqv(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_collect_entries_al4dgqv F;
    gm_b16_8 gm_l1; /* rel */
    void * gm_l2; /* out */
    gm_b16_8 gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    gm_b16_8 gm_l9; /* name */
    gm_b16_8 gm_l10; /* path */
    gm_b16_8 gm_l11; /* entry_rel */
    gm_b16_8 gm_l12; /* target */
    GM_STACK_CHECK(&F, 1126u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf1bjg81u0glv gm_l13;
    gm_tl572d7579hns gm_l14;
    gm_t3ujhu6qph7de gm_l15;
    gm_tl572d7579hns gm_l16;
    {
        gm_trqfvmjtt4sij t13;
        gm_f_list_epvducg((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t13;
    }
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_vg4gp98((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t14;
    }
    gm_b16_8 t15 = F.l0;
    gm_l5 = t15;
    {
        gm_node wn16 = {.eff = 2076700068, .kind = GM_LIT, .clauses = gm_hl8ubgvihbvs, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t19 = gm_l5;
        gm_b0_1 t20 = gm_f_entries_44o5n9f_sdfd5c3((void *)NULL, (&wn16), NULL, t19);
        if (gm_unw.kind) {
            goto gm_ll18;
        }
    }
    goto gm_ls21;
gm_ll18:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we17; }
    goto gm_lad;
gm_ls21:;
gm_lb1:;
we17:;
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
    gm_l6 = t23;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t25 = gm_l7;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb2;
            }
            {
                uint64_t t28 = gm_l7;
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t31 = gm_l7;
                gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t29) + (uintptr_t)t31 * 16));
                GM_ST(uint64_t, ((uint8_t *)&gm_l13 + 0), t28);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l13 + 8), t32);
                {
                    {
                        uint64_t t33 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                        gm_l8 = t33;
                        gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l13) + 8));
                        gm_l9 = t34;
                        gm_b16_8 t35 = gm_l9;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sp7ec3ksfdilk));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(4));
                        uint8_t t37 = (gm_eq0iqiubfm7e(((uint8_t *)&t35), ((uint8_t *)&t36)));
                        if (t37) {
                            goto gm_lb4;
                        }
                        gm_b16_8 t38 = F.l0;
                        gm_b16_8 t39 = gm_l9;
                        gm_b16_8 t40 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t38, t39);
                        if (gm_unw.kind) {
                            goto gm_ll24;
                        }
                        gm_l10 = t40;
                        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint8_t t42 = ((t41 == ((uint64_t)0ULL)));
                        if (t42) {
                            gm_b16_8 t43 = gm_l9;
                            gm_l11 = t43;
                        } else {
                            gm_b16_8 t44 = gm_l1;
                            gm_b16_8 t45 = gm_l9;
                            gm_t6j6smj7qoctu t46;
                            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t44);
                            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 16), t45);
                            gm_b16_8 t47 = gm_f_format_d801g52((void *)NULL, cx, NULL, &t46);
                            if (gm_unw.kind) {
                                goto gm_ll24;
                            }
                            gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&t47));
                            gm_l11 = t48;
                        }
                        void * t49 = GM_LD(void *, ((uint8_t *)&F.l4));
                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                        uint64_t t51 = gm_l8;
                        if ((uintptr_t)t51 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t51, t50, gm_srcbq9k9kvdokbf, 232, 15);
                        {
                            {
                                uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t49) + (uintptr_t)t51 * 1) + 0));
                                uint8_t t53 = (uint8_t)(t52 == ((uint8_t)1ULL));
                                if (!t53) {
                                    goto gm_lb8;
                                }
                                gm_b16_8 t54 = gm_l10;
                                gm_b16_8 t55 = gm_l11;
                                void * t56 = gm_l2;
                                gm_f_collect_entries_al4dgqv((void *)&gm_l14, (void *)NULL, cx, NULL, t54, t55, t56);
                                if (gm_unw.kind) {
                                    goto gm_ll24;
                                }
                                uint8_t t57 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                                if (t57) {
                                } else {
                                    gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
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
                            {
                                uint8_t t59 = GM_LD(uint8_t, ((((uint8_t *)t49) + (uintptr_t)t51 * 1) + 0));
                                uint8_t t60 = (uint8_t)(t59 == ((uint8_t)0ULL));
                                if (!t60) {
                                    goto gm_lb9;
                                }
                                {
                                    void * t61 = gm_l2;
                                    gm_b16_8 t62 = gm_l11;
                                    gm_b16_8 t63 = gm_l10;
                                    gm_th2lqbo77pvsc t64;
                                    memset(&t64, 0, sizeof t64);
                                    gm_tji6flc1b40vj t65;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t62);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t65 + 16), t63);
                                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t65 + 32), t64);
                                    gm_b0_1 t66 = gm_f_push_af3r83c((void *)NULL, cx, NULL, t61, &t65);
                                    if (gm_unw.kind) {
                                        goto gm_ll24;
                                    }
                                }
                                goto gm_lb7;
                            }
gm_lb9:;
                            {
                                uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t49) + (uintptr_t)t51 * 1) + 0));
                                uint8_t t68 = (uint8_t)(t67 == ((uint8_t)2ULL));
                                if (!t68) {
                                    goto gm_lb10;
                                }
                                {
                                    gm_b16_8 t69 = gm_l10;
                                    gm_f_link_target_lkg20fb((void *)&gm_l15, (void *)NULL, cx, NULL, t69);
                                    if (gm_unw.kind) {
                                        goto gm_ll24;
                                    }
                                }
                                uint8_t t70 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                                if (t70) {
                                } else {
                                    gm_b16_8 t71 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t71);
                                    goto gm_fdone;
                                }
                                gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                                gm_l12 = t72;
                                {
                                    gm_b16_8 t73 = gm_l11;
                                    gm_b16_8 t74 = gm_l12;
                                    gm_f_check_link_glakqpq((void *)&gm_l16, (void *)NULL, cx, NULL, t73, t74);
                                    if (gm_unw.kind) {
                                        goto gm_ll24;
                                    }
                                }
                                uint8_t t75 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                                if (t75) {
                                } else {
                                    gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t76);
                                    goto gm_fdone;
                                }
                                {
                                    void * t77 = gm_l2;
                                    gm_b16_8 t78 = gm_l11;
                                    gm_b16_8 t79 = gm_l10;
                                    gm_b16_8 t80 = gm_l12;
                                    gm_th2lqbo77pvsc t81;
                                    GM_ST(uint8_t, (uint8_t *)&t81 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t81 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t81 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t81), t80);
                                    ((uint8_t *)&t81)[16] = 1;
                                    gm_tji6flc1b40vj t82;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t82 + 0), t78);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t82 + 16), t79);
                                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t82 + 32), t81);
                                    gm_b0_1 t83 = gm_f_push_af3r83c((void *)NULL, cx, NULL, t77, &t82);
                                    if (gm_unw.kind) {
                                        goto gm_ll24;
                                    }
                                }
                                goto gm_lb7;
                            }
gm_lb10:;
                            {
                                uint8_t t84 = GM_LD(uint8_t, ((((uint8_t *)t49) + (uintptr_t)t51 * 1) + 0));
                                uint8_t t85 = (uint8_t)(t84 == ((uint8_t)3ULL));
                                if (!t85) {
                                    goto gm_lb11;
                                }
                                goto gm_lb7;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 232, 9);
                        }
gm_lb7:;
                        goto gm_lb5;
                    }
gm_lb6:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 228, 5);
                }
gm_lb5:;
            }
gm_lb4:;
            uint64_t t86 = gm_l7;
            uint64_t t87 = (uint64_t)((uint64_t)t86 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t87;
        }
    }
    goto gm_ls88;
gm_ll24:;
    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb2; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb4; }
    }
    goto gm_lad;
gm_ls88:;
gm_lb2:;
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
__attribute__((aligned(4))) void gm_f_collect_entries_al4dgqv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_collect_entries_al4dgqv F;
    gm_b16_8 gm_l1; /* rel */
    void * gm_l2; /* out */
    gm_b16_8 gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    gm_b16_8 gm_l9; /* name */
    gm_b16_8 gm_l10; /* path */
    gm_b16_8 gm_l11; /* entry_rel */
    gm_b16_8 gm_l12; /* target */
    GM_STACK_CHECK(&F, 1126u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf1bjg81u0glv gm_l13;
    gm_tl572d7579hns gm_l14;
    gm_t3ujhu6qph7de gm_l15;
    gm_tl572d7579hns gm_l16;
    {
        gm_trqfvmjtt4sij t13;
        gm_f_list_epvducg_sso7d0d((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t13;
    }
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_vg4gp98_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t14;
    }
    gm_b16_8 t15 = F.l0;
    gm_l5 = t15;
    {
        gm_node wn16 = {.eff = 2076700068, .kind = GM_LIT, .clauses = gm_hl8ubgvihbvs_sso7d0d, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t19 = gm_l5;
        gm_b0_1 t20 = gm_f_entries_44o5n9f_su9jgss((void *)NULL, (&wn16), NULL, t19);
        if (gm_unw.kind) {
            goto gm_ll18;
        }
    }
    goto gm_ls21;
gm_ll18:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we17; }
    goto gm_lad;
gm_ls21:;
gm_lb1:;
we17:;
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
    gm_l6 = t23;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t25 = gm_l7;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb2;
            }
            {
                uint64_t t28 = gm_l7;
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t31 = gm_l7;
                gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t29) + (uintptr_t)t31 * 16));
                GM_ST(uint64_t, ((uint8_t *)&gm_l13 + 0), t28);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l13 + 8), t32);
                {
                    {
                        uint64_t t33 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                        gm_l8 = t33;
                        gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l13) + 8));
                        gm_l9 = t34;
                        gm_b16_8 t35 = gm_l9;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sp7ec3ksfdilk));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(4));
                        uint8_t t37 = (gm_eq0iqiubfm7e(((uint8_t *)&t35), ((uint8_t *)&t36)));
                        if (t37) {
                            goto gm_lb4;
                        }
                        gm_b16_8 t38 = F.l0;
                        gm_b16_8 t39 = gm_l9;
                        gm_b16_8 t40 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t38, t39);
                        if (gm_unw.kind) {
                            goto gm_ll24;
                        }
                        gm_l10 = t40;
                        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint8_t t42 = ((t41 == ((uint64_t)0ULL)));
                        if (t42) {
                            gm_b16_8 t43 = gm_l9;
                            gm_l11 = t43;
                        } else {
                            gm_b16_8 t44 = gm_l1;
                            gm_b16_8 t45 = gm_l9;
                            gm_t6j6smj7qoctu t46;
                            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t44);
                            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 16), t45);
                            gm_b16_8 t47 = gm_f_format_d801g52_sso7d0d((void *)NULL, cx, NULL, &t46);
                            if (gm_unw.kind) {
                                goto gm_ll24;
                            }
                            gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&t47));
                            gm_l11 = t48;
                        }
                        void * t49 = GM_LD(void *, ((uint8_t *)&F.l4));
                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                        uint64_t t51 = gm_l8;
                        if ((uintptr_t)t51 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t51, t50, gm_srcbq9k9kvdokbf, 232, 15);
                        {
                            {
                                uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t49) + (uintptr_t)t51 * 1) + 0));
                                uint8_t t53 = (uint8_t)(t52 == ((uint8_t)1ULL));
                                if (!t53) {
                                    goto gm_lb8;
                                }
                                gm_b16_8 t54 = gm_l10;
                                gm_b16_8 t55 = gm_l11;
                                void * t56 = gm_l2;
                                gm_f_collect_entries_al4dgqv_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t54, t55, t56);
                                if (gm_unw.kind) {
                                    goto gm_ll24;
                                }
                                uint8_t t57 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                                if (t57) {
                                } else {
                                    gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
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
                            {
                                uint8_t t59 = GM_LD(uint8_t, ((((uint8_t *)t49) + (uintptr_t)t51 * 1) + 0));
                                uint8_t t60 = (uint8_t)(t59 == ((uint8_t)0ULL));
                                if (!t60) {
                                    goto gm_lb9;
                                }
                                {
                                    void * t61 = gm_l2;
                                    gm_b16_8 t62 = gm_l11;
                                    gm_b16_8 t63 = gm_l10;
                                    gm_th2lqbo77pvsc t64;
                                    memset(&t64, 0, sizeof t64);
                                    gm_tji6flc1b40vj t65;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t62);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t65 + 16), t63);
                                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t65 + 32), t64);
                                    gm_b0_1 t66 = gm_f_push_af3r83c_sso7d0d((void *)NULL, cx, NULL, t61, &t65);
                                    if (gm_unw.kind) {
                                        goto gm_ll24;
                                    }
                                }
                                goto gm_lb7;
                            }
gm_lb9:;
                            {
                                uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t49) + (uintptr_t)t51 * 1) + 0));
                                uint8_t t68 = (uint8_t)(t67 == ((uint8_t)2ULL));
                                if (!t68) {
                                    goto gm_lb10;
                                }
                                {
                                    gm_b16_8 t69 = gm_l10;
                                    gm_f_link_target_lkg20fb_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t69);
                                    if (gm_unw.kind) {
                                        goto gm_ll24;
                                    }
                                }
                                uint8_t t70 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                                if (t70) {
                                } else {
                                    gm_b16_8 t71 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t71);
                                    goto gm_fdone;
                                }
                                gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                                gm_l12 = t72;
                                {
                                    gm_b16_8 t73 = gm_l11;
                                    gm_b16_8 t74 = gm_l12;
                                    gm_f_check_link_glakqpq_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t73, t74);
                                    if (gm_unw.kind) {
                                        goto gm_ll24;
                                    }
                                }
                                uint8_t t75 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                                if (t75) {
                                } else {
                                    gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t76);
                                    goto gm_fdone;
                                }
                                {
                                    void * t77 = gm_l2;
                                    gm_b16_8 t78 = gm_l11;
                                    gm_b16_8 t79 = gm_l10;
                                    gm_b16_8 t80 = gm_l12;
                                    gm_th2lqbo77pvsc t81;
                                    GM_ST(uint8_t, (uint8_t *)&t81 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t81 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t81 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t81), t80);
                                    ((uint8_t *)&t81)[16] = 1;
                                    gm_tji6flc1b40vj t82;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t82 + 0), t78);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t82 + 16), t79);
                                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t82 + 32), t81);
                                    gm_b0_1 t83 = gm_f_push_af3r83c_sso7d0d((void *)NULL, cx, NULL, t77, &t82);
                                    if (gm_unw.kind) {
                                        goto gm_ll24;
                                    }
                                }
                                goto gm_lb7;
                            }
gm_lb10:;
                            {
                                uint8_t t84 = GM_LD(uint8_t, ((((uint8_t *)t49) + (uintptr_t)t51 * 1) + 0));
                                uint8_t t85 = (uint8_t)(t84 == ((uint8_t)3ULL));
                                if (!t85) {
                                    goto gm_lb11;
                                }
                                goto gm_lb7;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 232, 9);
                        }
gm_lb7:;
                        goto gm_lb5;
                    }
gm_lb6:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 228, 5);
                }
gm_lb5:;
            }
gm_lb4:;
            uint64_t t86 = gm_l7;
            uint64_t t87 = (uint64_t)((uint64_t)t86 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t87;
        }
    }
    goto gm_ls88;
gm_ll24:;
    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb2; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb4; }
    }
    goto gm_lad;
gm_ls88:;
gm_lb2:;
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_db_tssgvk0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_db_tssgvk0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_downloads_vdenqu5(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_downloads_vdenqu5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_fetch_mirror_q06gvv0(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_fetch_mirror_q06gvv0 F;
    gm_b16_8 gm_l0; /* db */
    gm_b16_8 gm_l1; /* url */
    gm_b16_8 gm_l2; /* p */
    gm_b0_8 gm_l5; /* <temporary array> */
    gm_b16_8 gm_l6; /* e */
    GM_STACK_CHECK(&F, 1110u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l7;
    gm_tl572d7579hns gm_l8;
    gm_t3ujhu6qph7de gm_l9;
    gm_b16_8 gm_l10;
    gm_t3ujhu6qph7de gm_l11;
    gm_b16_8 t4 = gm_l0;
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sbpcdsg6ifd91));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(4));
    gm_b16_8 t6 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t7 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t8 = (uint8_t)!t7;
    if (t8) {
        {
            {
                {
                    gm_b16_8 t9 = gm_l0;
                    gm_f_parent_4i83qet((void *)&gm_l7, (void *)NULL, cx, NULL, t9);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
                if (!t10) {
                    goto gm_lb2;
                }
                gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                gm_l2 = t11;
                {
                    gm_b16_8 t12 = gm_l2;
                    gm_f_make_dirs_gbp8nfr((void *)&gm_l8, (void *)NULL, cx, NULL, t12);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                if (t13) {
                } else {
                    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t14);
                    goto gm_fdone;
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            gm_b16_8 t15;
            GM_ST(void *, (uint8_t *)&t15, (void *)(gm_suass5sid4b6e));
            GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(4));
            gm_b16_8 t16;
            GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sr899jbhl9noj));
            GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(2));
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sv4jvo5eoeo8t));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(6));
            gm_b16_8 t18 = gm_l0;
            gm_tdmi4fk9nhqa7 t19;
            GM_ST(gm_b16_8, ((uint8_t *)&t19 + 0), t15);
            GM_ST(gm_b16_8, ((uint8_t *)&t19 + 16), t16);
            GM_ST(gm_b16_8, ((uint8_t *)&t19 + 32), t17);
            GM_ST(gm_b16_8, ((uint8_t *)&t19 + 48), t18);
            F.l3 = t19;
        }
        {
            gm_th2lqbo77pvsc t20;
            memset(&t20, 0, sizeof t20);
            void * t21 = (void *)((uint8_t *)&F.l3);
            uint64_t t22 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t21 + (uintptr_t)((uint64_t)0ULL) * 16)));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
            gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
            gm_b16_8 t25 = gm_f_empty_slice_5nn7ph0();
            gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
            gm_f_git_uu8ibkt((void *)&gm_l9, (void *)NULL, cx, NULL, &t20, t24, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
        if (t27) {
        } else {
            gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t28);
            goto gm_fdone;
        }
        gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
    }
    {
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s6pnfrub0rj1t));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(5));
        gm_b16_8 t31;
        GM_ST(void *, (uint8_t *)&t31, (void *)(gm_sr899jbhl9noj));
        GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(2));
        gm_b16_8 t32;
        GM_ST(void *, (uint8_t *)&t32, (void *)(gm_si33msf4t0sbn));
        GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(7));
        gm_b16_8 t33;
        GM_ST(void *, (uint8_t *)&t33, (void *)(gm_sb423ab672pgh));
        GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(7));
        gm_b16_8 t34;
        GM_ST(void *, (uint8_t *)&t34, (void *)(gm_s9pknf9g05okt));
        GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(2));
        gm_b16_8 t35 = gm_l1;
        gm_b16_8 t36;
        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sl7p035rs001b));
        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(26));
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s0tnnm2dhgmh2));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(24));
        gm_b16_8 t38;
        GM_ST(void *, (uint8_t *)&t38, (void *)(gm_sb86a9k7pfmnh));
        GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(21));
        gm_t142fel6vb03l t39;
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t30);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 16), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 32), t32);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 48), t33);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 64), t34);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 80), t35);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 96), t36);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 112), t37);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 128), t38);
        F.l4 = t39;
    }
    {
        gm_b16_8 t40 = gm_l0;
        gm_th2lqbo77pvsc t41;
        GM_ST(uint8_t, (uint8_t *)&t41 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t41 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t41 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t41), t40);
        ((uint8_t *)&t41)[16] = 1;
        void * t42 = (void *)((uint8_t *)&F.l4);
        uint64_t t43 = ((uintptr_t)((uint64_t)9ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t44;
        GM_ST(void *, (uint8_t *)&t44, (void *)(((uint8_t *)t42 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(t43));
        gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
        void * t46 = (void *)((uint8_t *)&gm_l5);
        uint64_t t47 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t48;
        GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t46 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
        gm_f_git_uu8ibkt((void *)&gm_l11, (void *)NULL, cx, NULL, &t41, t45, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t49 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t49) {
        gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
        gm_l10 = t50;
    } else {
        gm_b16_8 t51 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
        gm_l6 = t51;
        {
            gm_b16_8 t52 = gm_l1;
            gm_b16_8 t53 = gm_l6;
            gm_t6j6smj7qoctu t54;
            GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t52);
            GM_ST(gm_b16_8, ((uint8_t *)&t54 + 16), t53);
            gm_b16_8 t55 = gm_f_format_nvg3me5((void *)NULL, cx, NULL, &t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t56);
            goto gm_fdone;
        }
    }
    gm_b16_8 t57 = gm_l10;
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
inline __attribute__((aligned(4))) void gm_f_fetch_mirror_q06gvv0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_fetch_mirror_q06gvv0 F;
    gm_b16_8 gm_l0; /* db */
    gm_b16_8 gm_l1; /* url */
    gm_b16_8 gm_l2; /* p */
    gm_b0_8 gm_l5; /* <temporary array> */
    gm_b16_8 gm_l6; /* e */
    GM_STACK_CHECK(&F, 1110u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l7;
    gm_tl572d7579hns gm_l8;
    gm_t3ujhu6qph7de gm_l9;
    gm_b16_8 gm_l10;
    gm_t3ujhu6qph7de gm_l11;
    gm_b16_8 t4 = gm_l0;
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sbpcdsg6ifd91));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(4));
    gm_b16_8 t6 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t7 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t8 = (uint8_t)!t7;
    if (t8) {
        {
            {
                {
                    gm_b16_8 t9 = gm_l0;
                    gm_f_parent_4i83qet_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t9);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
                if (!t10) {
                    goto gm_lb2;
                }
                gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                gm_l2 = t11;
                {
                    gm_b16_8 t12 = gm_l2;
                    gm_f_make_dirs_gbp8nfr_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t12);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                if (t13) {
                } else {
                    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t14);
                    goto gm_fdone;
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            gm_b16_8 t15;
            GM_ST(void *, (uint8_t *)&t15, (void *)(gm_suass5sid4b6e));
            GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(4));
            gm_b16_8 t16;
            GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sr899jbhl9noj));
            GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(2));
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sv4jvo5eoeo8t));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(6));
            gm_b16_8 t18 = gm_l0;
            gm_tdmi4fk9nhqa7 t19;
            GM_ST(gm_b16_8, ((uint8_t *)&t19 + 0), t15);
            GM_ST(gm_b16_8, ((uint8_t *)&t19 + 16), t16);
            GM_ST(gm_b16_8, ((uint8_t *)&t19 + 32), t17);
            GM_ST(gm_b16_8, ((uint8_t *)&t19 + 48), t18);
            F.l3 = t19;
        }
        {
            gm_th2lqbo77pvsc t20;
            memset(&t20, 0, sizeof t20);
            void * t21 = (void *)((uint8_t *)&F.l3);
            uint64_t t22 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t21 + (uintptr_t)((uint64_t)0ULL) * 16)));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
            gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
            gm_b16_8 t25 = gm_f_empty_slice_5nn7ph0();
            gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
            gm_f_git_uu8ibkt_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, &t20, t24, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
        if (t27) {
        } else {
            gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t28);
            goto gm_fdone;
        }
        gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
    }
    {
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s6pnfrub0rj1t));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(5));
        gm_b16_8 t31;
        GM_ST(void *, (uint8_t *)&t31, (void *)(gm_sr899jbhl9noj));
        GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(2));
        gm_b16_8 t32;
        GM_ST(void *, (uint8_t *)&t32, (void *)(gm_si33msf4t0sbn));
        GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(7));
        gm_b16_8 t33;
        GM_ST(void *, (uint8_t *)&t33, (void *)(gm_sb423ab672pgh));
        GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(7));
        gm_b16_8 t34;
        GM_ST(void *, (uint8_t *)&t34, (void *)(gm_s9pknf9g05okt));
        GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(2));
        gm_b16_8 t35 = gm_l1;
        gm_b16_8 t36;
        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sl7p035rs001b));
        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(26));
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s0tnnm2dhgmh2));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(24));
        gm_b16_8 t38;
        GM_ST(void *, (uint8_t *)&t38, (void *)(gm_sb86a9k7pfmnh));
        GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(21));
        gm_t142fel6vb03l t39;
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t30);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 16), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 32), t32);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 48), t33);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 64), t34);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 80), t35);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 96), t36);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 112), t37);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 128), t38);
        F.l4 = t39;
    }
    {
        gm_b16_8 t40 = gm_l0;
        gm_th2lqbo77pvsc t41;
        GM_ST(uint8_t, (uint8_t *)&t41 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t41 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t41 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t41), t40);
        ((uint8_t *)&t41)[16] = 1;
        void * t42 = (void *)((uint8_t *)&F.l4);
        uint64_t t43 = ((uintptr_t)((uint64_t)9ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t44;
        GM_ST(void *, (uint8_t *)&t44, (void *)(((uint8_t *)t42 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(t43));
        gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
        void * t46 = (void *)((uint8_t *)&gm_l5);
        uint64_t t47 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t48;
        GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t46 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
        gm_f_git_uu8ibkt_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, &t41, t45, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t49 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t49) {
        gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
        gm_l10 = t50;
    } else {
        gm_b16_8 t51 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
        gm_l6 = t51;
        {
            gm_b16_8 t52 = gm_l1;
            gm_b16_8 t53 = gm_l6;
            gm_t6j6smj7qoctu t54;
            GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t52);
            GM_ST(gm_b16_8, ((uint8_t *)&t54 + 16), t53);
            gm_b16_8 t55 = gm_f_format_nvg3me5_sso7d0d((void *)NULL, cx, NULL, &t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t56);
            goto gm_fdone;
        }
    }
    gm_b16_8 t57 = gm_l10;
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
extern __attribute__((aligned(4))) uint32_t gm_f_fn_8khn838(uint32_t a0, uint8_t a1);
extern __attribute__((aligned(4))) uint8_t gm_f_fn_h8p4ukt(void * a0, void * a1);
extern __attribute__((aligned(4))) uint32_t gm_f_fn_ic894he(uint32_t a0, uint8_t a1);
extern __attribute__((aligned(4))) uint32_t gm_f_fn_klopsmo(uint32_t a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_36hlp7s(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_for_body_36hlp7s F;
    gm_te2n4j2vtm53d gm_l0; /* <item> */
    gm_te2n4j2vtm53d gm_l1; /* r */
    gm_toe5fmr3vvf4d gm_l2; /* err */
    gm_tibupt4dmcqai gm_l3; /* e */
    GM_STACK_CHECK(&F, 299u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    memcpy(&gm_l0, a0, sizeof gm_l0);
    {
        {
            {
                memmove(((uint8_t *)&gm_l1), ((uint8_t *)&gm_l0), 32);
            }
            uint8_t t4 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
            if (t4) {
                memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l1) + 8), 24);
            } else {
                gm_toe5fmr3vvf4d t5 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l1) + 8));
                gm_l2 = t5;
                {
                    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_collect_entries_al4dgqv *)((&F.h)->up))->l0));
                    gm_toe5fmr3vvf4d t7 = gm_l2;
                    gm_b16_8 t8 = gm_f_io_message_p7jbrea(t7);
                    gm_t6j6smj7qoctu t9;
                    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t6);
                    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
                    gm_b16_8 t10 = gm_f_format_04pispc((void *)NULL, cx, NULL, &t9);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
                    gm_tl572d7579hns t12;
                    GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t12 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t12 + 4, 0);
                    ((uint8_t *)&t12)[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 8), t11);
                    uint8_t t13 = ((((uint8_t *)&t12))[0] != 0);
                    ((struct gm_fr_collect_entries_al4dgqv *)((&F.h)->up))->ret = t12;
                    gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t13;
                    goto gm_lad;
                }
            }
            {
                void * t14 = (void *)((uint8_t *)&((struct gm_fr_collect_entries_al4dgqv *)((&F.h)->up))->l3);
                gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                gm_b16_8 t16 = gm_f_dupe_g9iqpvn((void *)NULL, cx, NULL, t15, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kab2j15a6bl)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
                gm_b0_1 t18 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t14, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t19 = (void *)((uint8_t *)&((struct gm_fr_collect_entries_al4dgqv *)((&F.h)->up))->l4);
            gm_t9qkh0rsooc8d t20 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 16));
            gm_b0_1 t21 = gm_f_push_htd7vjn((void *)NULL, cx, NULL, t19, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 223, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_36hlp7s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_for_body_36hlp7s F;
    gm_te2n4j2vtm53d gm_l0; /* <item> */
    gm_te2n4j2vtm53d gm_l1; /* r */
    gm_toe5fmr3vvf4d gm_l2; /* err */
    gm_tibupt4dmcqai gm_l3; /* e */
    GM_STACK_CHECK(&F, 299u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    memcpy(&gm_l0, a0, sizeof gm_l0);
    {
        {
            {
                memmove(((uint8_t *)&gm_l1), ((uint8_t *)&gm_l0), 32);
            }
            uint8_t t4 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
            if (t4) {
                memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l1) + 8), 24);
            } else {
                gm_toe5fmr3vvf4d t5 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l1) + 8));
                gm_l2 = t5;
                {
                    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_collect_entries_al4dgqv *)((&F.h)->up))->l0));
                    gm_toe5fmr3vvf4d t7 = gm_l2;
                    gm_b16_8 t8 = gm_f_io_message_p7jbrea(t7);
                    gm_t6j6smj7qoctu t9;
                    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t6);
                    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
                    gm_b16_8 t10 = gm_f_format_04pispc_sso7d0d((void *)NULL, cx, NULL, &t9);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
                    gm_tl572d7579hns t12;
                    GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t12 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t12 + 4, 0);
                    ((uint8_t *)&t12)[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 8), t11);
                    uint8_t t13 = ((((uint8_t *)&t12))[0] != 0);
                    ((struct gm_fr_collect_entries_al4dgqv *)((&F.h)->up))->ret = t12;
                    gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t13;
                    goto gm_lad;
                }
            }
            {
                void * t14 = (void *)((uint8_t *)&((struct gm_fr_collect_entries_al4dgqv *)((&F.h)->up))->l3);
                gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                gm_b16_8 t16 = gm_f_dupe_g9iqpvn_sso7d0d((void *)NULL, cx, NULL, t15, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kab2j15a6bl)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
                gm_b0_1 t18 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t14, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t19 = (void *)((uint8_t *)&((struct gm_fr_collect_entries_al4dgqv *)((&F.h)->up))->l4);
            gm_t9qkh0rsooc8d t20 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 16));
            gm_b0_1 t21 = gm_f_push_htd7vjn_sso7d0d((void *)NULL, cx, NULL, t19, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 223, 5);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_48j23nk(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_48j23nk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_jhm4cip(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_k1ice0u(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_for_body_k1ice0u F;
    gm_t4eq5458r6e77 gm_l0; /* <item> */
    gm_t4eq5458r6e77 gm_l1; /* r */
    gm_tr8t556c30a53 gm_l2; /* e */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    memcpy(&gm_l0, a0, sizeof gm_l0);
    {
        {
            memmove(((uint8_t *)&gm_l1), ((uint8_t *)&gm_l0), 32);
            uint8_t t4 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
            if (t4) {
                memmove(((uint8_t *)&gm_l2), (((uint8_t *)&gm_l1) + 8), 24);
            } else {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            gm_t9qkh0rsooc8d t5 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 16));
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&t5) + 0));
            uint8_t t7 = (uint8_t)(!(t6 == ((uint8_t)2ULL)));
            gm_t9qkh0rsooc8d t8;
            GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)2ULL));
            if (t7) {
                gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                gm_closure t10 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_walk_modes_a6t3e94 *)((&F.h)->up))->l1));
                gm_b0_1 t11 = gm_f_apply_mode_u1ufilq((void *)NULL, cx, NULL, t9, t10);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 424, 5);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_li1e9pi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_rb4acgi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_rb4acgi F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    gm_b16_8 gm_l3; /* <tmp> */
    gm_b16_8 gm_l4; /* name */
    gm_b16_8 gm_l5; /* obj */
    gm_b16_8 gm_l6; /* target */
    gm_b16_8 gm_l7; /* t */
    gm_b16_8 gm_l8; /* b */
    GM_STACK_CHECK(&F, 750u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    {
        {
            gm_b16_8 t11 = gm_l0;
            gm_l1 = t11;
            gm_trqfvmjtt4sij t12;
            gm_f_list_epvducg((void *)&t12, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l2 = t12;
            gm_b16_8 t13 = gm_l1;
            gm_l3 = t13;
            {
                gm_node wn14 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlfhtq9vee81, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
                gm_b16_8 t17 = gm_l3;
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sksgae11pvk6p));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(1));
                gm_b0_1 t19 = gm_f_split_obtinjv_s97kn74((void *)NULL, (&wn14), NULL, t17, t18);
                if (gm_unw.kind) {
                    goto gm_ll16;
                }
            }
            goto gm_ls20;
gm_ll16:;
            if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
            gm_unw.kind = GM_NONE; goto we15; }
            goto gm_lad;
gm_ls20:;
gm_lb3:;
we15:;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
            uint8_t t22 = (t21 < ((uint64_t)2ULL));
            if (t22) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t23 = GM_LD(void *, ((uint8_t *)&F.l2));
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t24, gm_srcbq9k9kvdokbf, 138, 17);
            gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t23) + (uintptr_t)((uint64_t)0ULL) * 16));
            gm_l4 = t25;
            void * t26 = GM_LD(void *, ((uint8_t *)&F.l2));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t27, gm_srcbq9k9kvdokbf, 139, 16);
            gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t26) + (uintptr_t)((uint64_t)1ULL) * 16));
            gm_l5 = t28;
            gm_b16_8 t29 = gm_l5;
            gm_l6 = t29;
            {
                {
                    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                    uint8_t t31 = (t30 > ((uint64_t)2ULL));
                    if (!t31) {
                        goto gm_lb5;
                    }
                    void * t32 = GM_LD(void *, ((uint8_t *)&F.l2));
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t33, gm_srcbq9k9kvdokbf, 141, 30);
                    uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t32) + (uintptr_t)((uint64_t)2ULL) * 16) + 8));
                    uint8_t t35 = (t34 > ((uint64_t)0ULL));
                    if (!t35) {
                        goto gm_lb5;
                    }
                    void * t36 = GM_LD(void *, ((uint8_t *)&F.l2));
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t37, gm_srcbq9k9kvdokbf, 141, 58);
                    gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t36) + (uintptr_t)((uint64_t)2ULL) * 16));
                    gm_l6 = t38;
                    goto gm_lb4;
                }
gm_lb5:;
            }
gm_lb4:;
            {
                {
                    {
                        gm_b16_8 t39 = gm_l4;
                        gm_b16_8 t40;
                        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_soa7cbv241ih1));
                        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(10));
                        gm_f_strip_prefix_b4949s8((void *)&gm_l9, t39, t40);
                    }
                    uint8_t t41 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
                    if (!t41) {
                        goto gm_lb7;
                    }
                    gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
                    gm_l7 = t42;
                    {
                        void * t43 = (void *)((uint8_t *)&((struct gm_fr_list_refs_j3is1o5 *)((&F.h)->up))->l3);
                        gm_b16_8 t44 = gm_l7;
                        gm_b16_8 t45 = gm_l6;
                        gm_t6j6smj7qoctu t46;
                        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t44);
                        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 16), t45);
                        gm_b0_1 t47 = gm_f_push_p9io1lk((void *)NULL, cx, NULL, t43, &t46);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    {
                        {
                            gm_b16_8 t48 = gm_l4;
                            gm_b16_8 t49;
                            GM_ST(void *, (uint8_t *)&t49, (void *)(gm_soso4l0tj1pgt));
                            GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(11));
                            gm_f_strip_prefix_b4949s8((void *)&gm_l10, t48, t49);
                        }
                        uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                        if (!t50) {
                            goto gm_lb9;
                        }
                        gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                        gm_l8 = t51;
                        {
                            void * t52 = (void *)(((uint8_t *)&((struct gm_fr_list_refs_j3is1o5 *)((&F.h)->up))->l3) + 40);
                            gm_b16_8 t53 = gm_l8;
                            gm_b16_8 t54 = gm_l6;
                            gm_t6j6smj7qoctu t55;
                            GM_ST(gm_b16_8, ((uint8_t *)&t55 + 0), t53);
                            GM_ST(gm_b16_8, ((uint8_t *)&t55 + 16), t54);
                            gm_b0_1 t56 = gm_f_push_p9io1lk((void *)NULL, cx, NULL, t52, &t55);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_b16_8 t57 = gm_l4;
                    gm_b16_8 t58;
                    GM_ST(void *, (uint8_t *)&t58, (void *)(gm_s5bh8t3p9l4nk));
                    GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(15));
                    uint8_t t59 = (gm_eq0iqiubfm7e(((uint8_t *)&t57), ((uint8_t *)&t58)));
                    if (t59) {
                        gm_b16_8 t60 = gm_l6;
                        gm_th2lqbo77pvsc t61;
                        GM_ST(uint8_t, (uint8_t *)&t61 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t61 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t61 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t61), t60);
                        ((uint8_t *)&t61)[16] = 1;
                        GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&((struct gm_fr_list_refs_j3is1o5 *)((&F.h)->up))->l3) + 80), t61);
                    }
                }
gm_lb8:;
            }
gm_lb6:;
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 134, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_rb4acgi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_rb4acgi F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    gm_b16_8 gm_l3; /* <tmp> */
    gm_b16_8 gm_l4; /* name */
    gm_b16_8 gm_l5; /* obj */
    gm_b16_8 gm_l6; /* target */
    gm_b16_8 gm_l7; /* t */
    gm_b16_8 gm_l8; /* b */
    GM_STACK_CHECK(&F, 750u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    {
        {
            gm_b16_8 t11 = gm_l0;
            gm_l1 = t11;
            gm_trqfvmjtt4sij t12;
            gm_f_list_epvducg_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l2 = t12;
            gm_b16_8 t13 = gm_l1;
            gm_l3 = t13;
            {
                gm_node wn14 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlfhtq9vee81_sso7d0d, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
                gm_b16_8 t17 = gm_l3;
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sksgae11pvk6p));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(1));
                gm_b0_1 t19 = gm_f_split_obtinjv_s5lpdkb((void *)NULL, (&wn14), NULL, t17, t18);
                if (gm_unw.kind) {
                    goto gm_ll16;
                }
            }
            goto gm_ls20;
gm_ll16:;
            if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
            gm_unw.kind = GM_NONE; goto we15; }
            goto gm_lad;
gm_ls20:;
gm_lb3:;
we15:;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
            uint8_t t22 = (t21 < ((uint64_t)2ULL));
            if (t22) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t23 = GM_LD(void *, ((uint8_t *)&F.l2));
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t24, gm_srcbq9k9kvdokbf, 138, 17);
            gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t23) + (uintptr_t)((uint64_t)0ULL) * 16));
            gm_l4 = t25;
            void * t26 = GM_LD(void *, ((uint8_t *)&F.l2));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t27, gm_srcbq9k9kvdokbf, 139, 16);
            gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t26) + (uintptr_t)((uint64_t)1ULL) * 16));
            gm_l5 = t28;
            gm_b16_8 t29 = gm_l5;
            gm_l6 = t29;
            {
                {
                    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                    uint8_t t31 = (t30 > ((uint64_t)2ULL));
                    if (!t31) {
                        goto gm_lb5;
                    }
                    void * t32 = GM_LD(void *, ((uint8_t *)&F.l2));
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t33, gm_srcbq9k9kvdokbf, 141, 30);
                    uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t32) + (uintptr_t)((uint64_t)2ULL) * 16) + 8));
                    uint8_t t35 = (t34 > ((uint64_t)0ULL));
                    if (!t35) {
                        goto gm_lb5;
                    }
                    void * t36 = GM_LD(void *, ((uint8_t *)&F.l2));
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t37, gm_srcbq9k9kvdokbf, 141, 58);
                    gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t36) + (uintptr_t)((uint64_t)2ULL) * 16));
                    gm_l6 = t38;
                    goto gm_lb4;
                }
gm_lb5:;
            }
gm_lb4:;
            {
                {
                    {
                        gm_b16_8 t39 = gm_l4;
                        gm_b16_8 t40;
                        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_soa7cbv241ih1));
                        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(10));
                        gm_f_strip_prefix_b4949s8((void *)&gm_l9, t39, t40);
                    }
                    uint8_t t41 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
                    if (!t41) {
                        goto gm_lb7;
                    }
                    gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
                    gm_l7 = t42;
                    {
                        void * t43 = (void *)((uint8_t *)&((struct gm_fr_list_refs_j3is1o5 *)((&F.h)->up))->l3);
                        gm_b16_8 t44 = gm_l7;
                        gm_b16_8 t45 = gm_l6;
                        gm_t6j6smj7qoctu t46;
                        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t44);
                        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 16), t45);
                        gm_b0_1 t47 = gm_f_push_p9io1lk_sso7d0d((void *)NULL, cx, NULL, t43, &t46);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    {
                        {
                            gm_b16_8 t48 = gm_l4;
                            gm_b16_8 t49;
                            GM_ST(void *, (uint8_t *)&t49, (void *)(gm_soso4l0tj1pgt));
                            GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(11));
                            gm_f_strip_prefix_b4949s8((void *)&gm_l10, t48, t49);
                        }
                        uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                        if (!t50) {
                            goto gm_lb9;
                        }
                        gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                        gm_l8 = t51;
                        {
                            void * t52 = (void *)(((uint8_t *)&((struct gm_fr_list_refs_j3is1o5 *)((&F.h)->up))->l3) + 40);
                            gm_b16_8 t53 = gm_l8;
                            gm_b16_8 t54 = gm_l6;
                            gm_t6j6smj7qoctu t55;
                            GM_ST(gm_b16_8, ((uint8_t *)&t55 + 0), t53);
                            GM_ST(gm_b16_8, ((uint8_t *)&t55 + 16), t54);
                            gm_b0_1 t56 = gm_f_push_p9io1lk_sso7d0d((void *)NULL, cx, NULL, t52, &t55);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_b16_8 t57 = gm_l4;
                    gm_b16_8 t58;
                    GM_ST(void *, (uint8_t *)&t58, (void *)(gm_s5bh8t3p9l4nk));
                    GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(15));
                    uint8_t t59 = (gm_eq0iqiubfm7e(((uint8_t *)&t57), ((uint8_t *)&t58)));
                    if (t59) {
                        gm_b16_8 t60 = gm_l6;
                        gm_th2lqbo77pvsc t61;
                        GM_ST(uint8_t, (uint8_t *)&t61 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t61 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t61 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t61), t60);
                        ((uint8_t *)&t61)[16] = 1;
                        GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&((struct gm_fr_list_refs_j3is1o5 *)((&F.h)->up))->l3) + 80), t61);
                    }
                }
gm_lb8:;
            }
gm_lb6:;
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 134, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_sc4ajse(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_sc4ajse F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK(&F, 114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t6 = gm_l0;
            gm_l1 = t6;
            {
                {
                    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint8_t t8 = (t7 > ((uint64_t)0ULL));
                    if (!t8) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t9 = gm_l1;
                    gm_b16_8 t10;
                    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sl3q52ep6aa53));
                    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(1));
                    uint8_t t11 = (!gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
                    if (!t11) {
                        goto gm_lb4;
                    }
                    void * t12 = (void *)((uint8_t *)&((struct gm_fr_path_names_j9i34l1 *)((&F.h)->up))->l1);
                    gm_b16_8 t13 = gm_l1;
                    gm_b0_1 t14 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t12, t13);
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
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 248, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_sc4ajse_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_sc4ajse F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK(&F, 114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t6 = gm_l0;
            gm_l1 = t6;
            {
                {
                    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint8_t t8 = (t7 > ((uint64_t)0ULL));
                    if (!t8) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t9 = gm_l1;
                    gm_b16_8 t10;
                    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sl3q52ep6aa53));
                    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(1));
                    uint8_t t11 = (!gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
                    if (!t11) {
                        goto gm_lb4;
                    }
                    void * t12 = (void *)((uint8_t *)&((struct gm_fr_path_names_j9i34l1 *)((&F.h)->up))->l1);
                    gm_b16_8 t13 = gm_l1;
                    gm_b0_1 t14 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t12, t13);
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
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 248, 5);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_uffukrf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_uffukrf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_ukps8ob(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_ukps8ob F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    gm_b16_8 gm_l3; /* <tmp> */
    gm_b16_8 gm_l4; /* t */
    GM_STACK_CHECK(&F, 290u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l5;
    {
        {
            gm_b16_8 t7 = gm_l0;
            gm_l1 = t7;
            gm_trqfvmjtt4sij t8;
            gm_f_list_epvducg((void *)&t8, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l2 = t8;
            gm_b16_8 t9 = gm_l1;
            gm_l3 = t9;
            {
                gm_node wn10 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlah2egrpmbv, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
                gm_b16_8 t13 = gm_l3;
                gm_b16_8 t14;
                GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sksgae11pvk6p));
                GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(1));
                gm_b0_1 t15 = gm_f_split_obtinjv_s57093f((void *)NULL, (&wn10), NULL, t13, t14);
                if (gm_unw.kind) {
                    goto gm_ll12;
                }
            }
            goto gm_ls16;
gm_ll12:;
            if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
            gm_unw.kind = GM_NONE; goto we11; }
            goto gm_lad;
gm_ls16:;
gm_lb3:;
we11:;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
            uint8_t t18 = (t17 > ((uint64_t)1ULL));
            if (t18) {
                {
                    {
                        void * t19 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t20, gm_srcbq9k9kvdokbf, 172, 38);
                        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t19) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t22;
                        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_soa7cbv241ih1));
                        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(10));
                        gm_f_strip_prefix_b4949s8((void *)&gm_l5, t21, t22);
                        uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
                        if (!t23) {
                            goto gm_lb5;
                        }
                        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                        gm_l4 = t24;
                        void * t25 = (void *)((uint8_t *)&((struct gm_fr_remote_tags_rssa7s7 *)((&F.h)->up))->l5);
                        gm_b16_8 t26 = gm_l4;
                        gm_b0_1 t27 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t25, t26);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                }
gm_lb4:;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 168, 5);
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
__attribute__((aligned(4))) void gm_f_git_uu8ibkt(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_git_uu8ibkt F;
    gm_th2lqbo77pvsc gm_l0; /* git_dir */
    gm_b16_8 gm_l1; /* args */
    gm_b16_8 gm_l2; /* env */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* v */
    gm_b16_8 gm_l7; /* d */
    gm_b16_8 gm_l9; /* sub */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l12; /* a */
    GM_STACK_CHECK(&F, 1010u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&gm_l0, a0, sizeof gm_l0);
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l13;
    uint8_t gm_l14;
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_epvducg((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t16;
    }
    void * t17 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t18;
    GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s205esok2u8pk));
    GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(3));
    gm_b0_1 t19 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t20 = (void *)((uint8_t *)gm_c3c901bgg39);
    uint64_t t21 = ((uintptr_t)((uint64_t)6ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
    gm_l4 = t22;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t23 = gm_l5;
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t28 = gm_l5;
                {
                    {
                        gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t26) + (uintptr_t)t28 * 16));
                        gm_l6 = t29;
                        void * t30 = (void *)((uint8_t *)&F.l3);
                        gm_b16_8 t31;
                        GM_ST(void *, (uint8_t *)&t31, (void *)(gm_s48n17gh1k2md));
                        GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(2));
                        gm_b0_1 t32 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t30, t31);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t33 = (void *)((uint8_t *)&F.l3);
                        gm_b16_8 t34 = gm_l6;
                        gm_b0_1 t35 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t33, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 75, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t36 = gm_l5;
            uint64_t t37 = (uint64_t)((uint64_t)t36 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t37;
        }
    }
gm_lb1:;
    void * t38 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t39;
    GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sg9gm9epbpvie));
    GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(21));
    gm_b0_1 t40 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t38, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t41 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t42 = gm_l2;
    gm_b0_1 t43 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t41, t42);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t44 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t45;
    GM_ST(void *, (uint8_t *)&t45, (void *)(gm_s0k6ioi39f878));
    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(3));
    gm_b0_1 t46 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t44, t45);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t47 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t48;
    GM_ST(void *, (uint8_t *)&t48, (void *)(gm_s4vd6e3mkiiso));
    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(2));
    gm_b0_1 t49 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t47, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t50 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t51;
    GM_ST(void *, (uint8_t *)&t51, (void *)(gm_sdmdremodiqov));
    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(24));
    gm_b0_1 t52 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t50, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l0))[16] != 0);
            if (!t53) {
                goto gm_lb7;
            }
            gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l0));
            gm_l7 = t54;
            void * t55 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t56;
            GM_ST(void *, (uint8_t *)&t56, (void *)(gm_s5hom3aej4i0k));
            GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(9));
            gm_b0_1 t57 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t55, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t58 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t59 = gm_l7;
            gm_b0_1 t60 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t58, t59);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    void * t61 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t62 = gm_l1;
    gm_b0_1 t63 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t61, t62);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
        gm_f_run_mj5dobu((void *)&F.l8, (void *)NULL, cx, NULL, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint32_t t66 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 4));
            uint8_t t67 = ((t66 == ((uint32_t)127ULL)));
            if (!t67) {
                goto gm_lb9;
            }
            gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 24));
            gm_b16_8 t69;
            GM_ST(void *, (uint8_t *)&t69, (void *)(gm_svbe9btc37i4e));
            GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(12));
            uint8_t t70 = gm_f_contains_gkki4kq(t68, t69);
            if (t70) {
                gm_l14 = ((uint8_t)1);
            } else {
                uint64_t t71 = GM_LD(uint64_t, ((((uint8_t *)&F.l8) + 24) + 8));
                uint8_t t72 = ((t71 == ((uint64_t)0ULL)));
                gm_l14 = t72;
            }
            uint8_t t73 = gm_l14;
            if (t73) {
                gm_l13 = ((uint8_t)1);
            } else {
                gm_b16_8 t74 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 24));
                gm_b16_8 t75;
                GM_ST(void *, (uint8_t *)&t75, (void *)(gm_seplj9699cert));
                GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(9));
                uint8_t t76 = gm_f_contains_gkki4kq(t74, t75);
                gm_l13 = t76;
            }
            uint8_t t77 = gm_l13;
            if (!t77) {
                goto gm_lb9;
            }
            gm_b16_8 t78;
            GM_ST(void *, (uint8_t *)&t78, (void *)(gm_srna48cropv35));
            GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(64));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t78);
            goto gm_fdone;
        }
gm_lb9:;
    }
gm_lb8:;
    uint8_t t79 = GM_LD(uint8_t, ((uint8_t *)&F.l8));
    if (t79) {
        gm_b16_8 t80 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t80);
        goto gm_fdone;
    }
    gm_b16_8 t81;
    GM_ST(void *, (uint8_t *)&t81, (void *)(gm_s0k6ioi39f878));
    GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(3));
    gm_l9 = t81;
    gm_b16_8 t82 = gm_l1;
    gm_l10 = t82;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t83 = gm_l11;
            uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t85 = (t83 < t84);
            if (!t85) {
                goto gm_lb10;
            }
            {
                void * t86 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t88 = gm_l11;
                {
                    {
                        gm_b16_8 t89 = GM_LD(gm_b16_8, (((uint8_t *)t86) + (uintptr_t)t88 * 16));
                        gm_l12 = t89;
                        gm_b16_8 t90 = gm_l12;
                        gm_b16_8 t91;
                        GM_ST(void *, (uint8_t *)&t91, (void *)(gm_skolmnfc0ccbd));
                        GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(1));
                        uint8_t t92 = gm_f_starts_with_6vvt01e(t90, t91);
                        uint8_t t93 = (uint8_t)!t92;
                        if (t93) {
                            gm_b16_8 t94 = gm_l12;
                            gm_l9 = t94;
                            goto gm_lb10;
                        }
                        goto gm_lb13;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 97, 5);
                }
gm_lb13:;
            }
gm_lb12:;
            uint64_t t95 = gm_l11;
            uint64_t t96 = (uint64_t)((uint64_t)t95 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t96;
        }
    }
gm_lb10:;
    {
        gm_b16_8 t97 = gm_l9;
        gm_b16_8 t98 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 24));
        gm_b16_8 t99 = gm_f_trim_fdrfe6i(t98);
        gm_t6j6smj7qoctu t100;
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t97);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 16), t99);
        gm_b16_8 t101 = gm_f_format_d5h9av5((void *)NULL, cx, NULL, &t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t102);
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
__attribute__((aligned(4))) void gm_f_git_uu8ibkt_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_git_uu8ibkt F;
    gm_th2lqbo77pvsc gm_l0; /* git_dir */
    gm_b16_8 gm_l1; /* args */
    gm_b16_8 gm_l2; /* env */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* v */
    gm_b16_8 gm_l7; /* d */
    gm_b16_8 gm_l9; /* sub */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l12; /* a */
    GM_STACK_CHECK(&F, 1010u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&gm_l0, a0, sizeof gm_l0);
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l13;
    uint8_t gm_l14;
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_epvducg_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t16;
    }
    void * t17 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t18;
    GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s205esok2u8pk));
    GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(3));
    gm_b0_1 t19 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t20 = (void *)((uint8_t *)gm_c3c901bgg39);
    uint64_t t21 = ((uintptr_t)((uint64_t)6ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
    gm_l4 = t22;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t23 = gm_l5;
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t28 = gm_l5;
                {
                    {
                        gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t26) + (uintptr_t)t28 * 16));
                        gm_l6 = t29;
                        void * t30 = (void *)((uint8_t *)&F.l3);
                        gm_b16_8 t31;
                        GM_ST(void *, (uint8_t *)&t31, (void *)(gm_s48n17gh1k2md));
                        GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(2));
                        gm_b0_1 t32 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t30, t31);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t33 = (void *)((uint8_t *)&F.l3);
                        gm_b16_8 t34 = gm_l6;
                        gm_b0_1 t35 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t33, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 75, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t36 = gm_l5;
            uint64_t t37 = (uint64_t)((uint64_t)t36 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t37;
        }
    }
gm_lb1:;
    void * t38 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t39;
    GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sg9gm9epbpvie));
    GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(21));
    gm_b0_1 t40 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t38, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t41 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t42 = gm_l2;
    gm_b0_1 t43 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t41, t42);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t44 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t45;
    GM_ST(void *, (uint8_t *)&t45, (void *)(gm_s0k6ioi39f878));
    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(3));
    gm_b0_1 t46 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t44, t45);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t47 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t48;
    GM_ST(void *, (uint8_t *)&t48, (void *)(gm_s4vd6e3mkiiso));
    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(2));
    gm_b0_1 t49 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t47, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t50 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t51;
    GM_ST(void *, (uint8_t *)&t51, (void *)(gm_sdmdremodiqov));
    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(24));
    gm_b0_1 t52 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t50, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l0))[16] != 0);
            if (!t53) {
                goto gm_lb7;
            }
            gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l0));
            gm_l7 = t54;
            void * t55 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t56;
            GM_ST(void *, (uint8_t *)&t56, (void *)(gm_s5hom3aej4i0k));
            GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(9));
            gm_b0_1 t57 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t55, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t58 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t59 = gm_l7;
            gm_b0_1 t60 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t58, t59);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    void * t61 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t62 = gm_l1;
    gm_b0_1 t63 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t61, t62);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
        gm_f_run_mj5dobu_sso7d0d((void *)&F.l8, (void *)NULL, cx, NULL, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint32_t t66 = GM_LD(uint32_t, (((uint8_t *)&F.l8) + 4));
            uint8_t t67 = ((t66 == ((uint32_t)127ULL)));
            if (!t67) {
                goto gm_lb9;
            }
            gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 24));
            gm_b16_8 t69;
            GM_ST(void *, (uint8_t *)&t69, (void *)(gm_svbe9btc37i4e));
            GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(12));
            uint8_t t70 = gm_f_contains_gkki4kq(t68, t69);
            if (t70) {
                gm_l14 = ((uint8_t)1);
            } else {
                uint64_t t71 = GM_LD(uint64_t, ((((uint8_t *)&F.l8) + 24) + 8));
                uint8_t t72 = ((t71 == ((uint64_t)0ULL)));
                gm_l14 = t72;
            }
            uint8_t t73 = gm_l14;
            if (t73) {
                gm_l13 = ((uint8_t)1);
            } else {
                gm_b16_8 t74 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 24));
                gm_b16_8 t75;
                GM_ST(void *, (uint8_t *)&t75, (void *)(gm_seplj9699cert));
                GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(9));
                uint8_t t76 = gm_f_contains_gkki4kq(t74, t75);
                gm_l13 = t76;
            }
            uint8_t t77 = gm_l13;
            if (!t77) {
                goto gm_lb9;
            }
            gm_b16_8 t78;
            GM_ST(void *, (uint8_t *)&t78, (void *)(gm_srna48cropv35));
            GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(64));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t78);
            goto gm_fdone;
        }
gm_lb9:;
    }
gm_lb8:;
    uint8_t t79 = GM_LD(uint8_t, ((uint8_t *)&F.l8));
    if (t79) {
        gm_b16_8 t80 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t80);
        goto gm_fdone;
    }
    gm_b16_8 t81;
    GM_ST(void *, (uint8_t *)&t81, (void *)(gm_s0k6ioi39f878));
    GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(3));
    gm_l9 = t81;
    gm_b16_8 t82 = gm_l1;
    gm_l10 = t82;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t83 = gm_l11;
            uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t85 = (t83 < t84);
            if (!t85) {
                goto gm_lb10;
            }
            {
                void * t86 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t88 = gm_l11;
                {
                    {
                        gm_b16_8 t89 = GM_LD(gm_b16_8, (((uint8_t *)t86) + (uintptr_t)t88 * 16));
                        gm_l12 = t89;
                        gm_b16_8 t90 = gm_l12;
                        gm_b16_8 t91;
                        GM_ST(void *, (uint8_t *)&t91, (void *)(gm_skolmnfc0ccbd));
                        GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(1));
                        uint8_t t92 = gm_f_starts_with_6vvt01e(t90, t91);
                        uint8_t t93 = (uint8_t)!t92;
                        if (t93) {
                            gm_b16_8 t94 = gm_l12;
                            gm_l9 = t94;
                            goto gm_lb10;
                        }
                        goto gm_lb13;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 97, 5);
                }
gm_lb13:;
            }
gm_lb12:;
            uint64_t t95 = gm_l11;
            uint64_t t96 = (uint64_t)((uint64_t)t95 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t96;
        }
    }
gm_lb10:;
    {
        gm_b16_8 t97 = gm_l9;
        gm_b16_8 t98 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 24));
        gm_b16_8 t99 = gm_f_trim_fdrfe6i(t98);
        gm_t6j6smj7qoctu t100;
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t97);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 16), t99);
        gm_b16_8 t101 = gm_f_format_d5h9av5_sso7d0d((void *)NULL, cx, NULL, &t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t102);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_prefix_mjtt9e0(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_prefix_mjtt9e0 F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l1; /* prefix */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    gm_b16_8 gm_l5; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 301u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf1bjg81u0glv gm_l6;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t9 = (t7 > t8);
    if (t9) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t10 = gm_l1;
    gm_l2 = t10;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l3;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                uint64_t t14 = gm_l3;
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t17 = gm_l3;
                gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t15) + (uintptr_t)t17 * 16));
                GM_ST(uint64_t, ((uint8_t *)&gm_l6 + 0), t14);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l6 + 8), t18);
                {
                    {
                        uint64_t t19 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t19;
                        gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 8));
                        gm_l5 = t20;
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t23 = gm_l4;
                        if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcbq9k9kvdokbf, 305, 12);
                        gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)t21) + (uintptr_t)t23 * 16));
                        gm_b16_8 t25 = gm_l5;
                        uint8_t t26 = (!gm_eq0iqiubfm7e(((uint8_t *)&t24), ((uint8_t *)&t25)));
                        if (t26) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 304, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t27 = gm_l3;
            uint64_t t28 = (uint64_t)((uint64_t)t27 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t28;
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
inline __attribute__((aligned(4))) uint8_t gm_f_inside_scope_9629nbr(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_inside_scope_9629nbr F;
    gm_b16_8 gm_l0; /* at */
    gm_b16_8 gm_l1; /* scopes */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t7 = gm_l1;
    gm_l2 = t7;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l3;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t13 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t11) + (uintptr_t)t13 * 40), 40);
                        gm_b16_8 t14 = gm_l0;
                        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
                        uint8_t t17 = gm_f_has_prefix_mjtt9e0(t14, t16);
                        if (t17) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 312, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t18 = gm_l3;
            uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t19;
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
inline __attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_last_used_6quhcig(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_last_used_6quhcig F;
    gm_b16_8 gm_l0; /* dir */
    gm_t5j14m8ru132p gm_l1; /* info */
    gm_t5j14m8ru132p gm_l2; /* info */
    GM_STACK_CHECK(&F, 386u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tih6h4avv5nrb gm_l3;
    gm_tih6h4avv5nrb gm_l4;
    {
        {
            {
                gm_b16_8 t6 = gm_l0;
                gm_b16_8 t7 = gm_f_stamp_of_li2ggn0((void *)NULL, cx, NULL, t6);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_node *pn8 = gm_find(cx, 2126215853);
                if (!pn8) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 471, 16);
                gm_tih6h4avv5nrb t9;
                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn8->clauses[5])((void *)&t9, pn8->env, pn8->hctx, pn8, t7);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l3 = t9;
            }
            uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
            if (!t10) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l3) + 8), 32);
            }
            int64_t t11 = GM_LD(int64_t, (((uint8_t *)&gm_l1) + 16));
            gm_t913bb735pvt5 t12;
            GM_ST(uint8_t, (uint8_t *)&t12 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t12 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t12 + 12, 0);
            GM_ST(int64_t, ((uint8_t *)&t12), t11);
            ((uint8_t *)&t12)[8] = 1;
            F.ret = t12;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            {
                gm_b16_8 t13 = gm_l0;
                gm_node *pn14 = gm_find(cx, 2126215853);
                if (!pn14) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 472, 16);
                gm_tih6h4avv5nrb t15;
                ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn14->clauses[5])((void *)&t15, pn14->env, pn14->hctx, pn14, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t15;
            }
            uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
            if (!t16) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&gm_l2), (((uint8_t *)&gm_l4) + 8), 32);
            }
            int64_t t17 = GM_LD(int64_t, (((uint8_t *)&gm_l2) + 16));
            gm_t913bb735pvt5 t18;
            GM_ST(uint8_t, (uint8_t *)&t18 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t18 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t18 + 12, 0);
            GM_ST(int64_t, ((uint8_t *)&t18), t17);
            ((uint8_t *)&t18)[8] = 1;
            F.ret = t18;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    gm_t913bb735pvt5 t19;
    memset(&t19, 0, sizeof t19);
    F.ret = t19;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t2doi72kmmlil gm_f_le_bytes_r7p21h4(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_le_bytes_r7p21h4 F;
    uint64_t gm_l0; /* n */
    gm_t2doi72kmmlil gm_l1; /* b */
    uint64_t gm_l2; /* v */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 170u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memset(((uint8_t *)&gm_l1), 0, 8);
    uint64_t t7 = gm_l0;
    uint64_t t8 = (uint64_t)t7;
    gm_l2 = t8;
    gm_l4 = ((uint64_t)0ULL);
    gm_l3 = ((uint64_t)8ULL);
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
                        uint64_t t13 = gm_l5;
                        uint64_t t14 = gm_l2;
                        uint64_t t15 = gm_l5;
                        uint64_t r16; bool o17 = __builtin_mul_overflow(((uint64_t)8ULL), t15, &r16);
                        if (o17) gm_trap("integer overflow in `*`", gm_srcbq9k9kvdokbf, 408, 38);
                        uint64_t t18 = r16;
                        unsigned __int128 n19 = (unsigned __int128)t18;
                        if (n19 >= 64) gm_trap_shift((uint64_t)n19, "u64", gm_srcbq9k9kvdokbf, 408, 29);
                        uint64_t t20 = (uint64_t)(t14 >> (int)n19);
                        uint8_t t21 = (uint8_t)t20;
                        GM_ST(uint8_t, (((uint8_t *)&gm_l1) + (uintptr_t)t13 * 1), t21);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 408, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t22 = gm_l4;
            uint64_t t23 = (uint64_t)((uint64_t)t22 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t23;
        }
    }
gm_lb1:;
    gm_t2doi72kmmlil t24 = gm_l1;
    F.ret = t24;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_link_at_qflj1mk(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_link_at_qflj1mk F;
    gm_b16_8 gm_l0; /* entries */
    gm_b16_8 gm_l1; /* at */
    gm_b16_8 gm_l2; /* joined */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 242u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t7 = gm_l1;
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_st3ja0nqi37bv));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(1));
    gm_b16_8 t9 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t9;
    gm_b16_8 t10 = gm_l0;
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
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t14) + (uintptr_t)t16 * 56), 56);
                        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                        gm_b16_8 t18 = gm_l2;
                        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
                        uint8_t t20 = (gm_eq0iqiubfm7e(((uint8_t *)&t17), ((uint8_t *)&t19)));
                        if (t20) {
                            memmove(gm_out, (((uint8_t *)&F.l5) + 32), 24);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 330, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l4;
            uint64_t t22 = (uint64_t)((uint64_t)t21 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t22;
        }
    }
gm_lb1:;
    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
inline __attribute__((aligned(4))) void gm_f_link_at_qflj1mk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_link_at_qflj1mk F;
    gm_b16_8 gm_l0; /* entries */
    gm_b16_8 gm_l1; /* at */
    gm_b16_8 gm_l2; /* joined */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 242u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t7 = gm_l1;
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_st3ja0nqi37bv));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(1));
    gm_b16_8 t9 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t9;
    gm_b16_8 t10 = gm_l0;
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
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t14) + (uintptr_t)t16 * 56), 56);
                        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                        gm_b16_8 t18 = gm_l2;
                        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
                        uint8_t t20 = (gm_eq0iqiubfm7e(((uint8_t *)&t17), ((uint8_t *)&t19)));
                        if (t20) {
                            memmove(gm_out, (((uint8_t *)&F.l5) + 32), 24);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 330, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l4;
            uint64_t t22 = (uint64_t)((uint64_t)t21 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t22;
        }
    }
gm_lb1:;
    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
inline __attribute__((aligned(4))) void gm_f_link_target_lkg20fb(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_link_target_lkg20fb F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l1; /* buf */
    gm_toe5fmr3vvf4d gm_l2; /* e */
    uint64_t gm_l3; /* n */
    GM_STACK_CHECK(&F, 329u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_thf5kr0is9u9i gm_l4;
    {
        gm_b16_8 t2 = gm_f_make_2ip78bj((void *)NULL, cx, NULL, ((uint64_t)4096ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kuohpul0pc6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l1 = t2;
    }
    gm_b16_8 t3 = gm_l0;
    gm_b16_8 t4 = gm_l1;
    gm_node *pn5 = gm_find(cx, 2126215853);
    if (!pn5) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 216, 10);
    gm_thf5kr0is9u9i t6;
    t6 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_b16_8, gm_b16_8))pn5->clauses[18])(pn5->env, pn5->hctx, pn5, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t6;
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t7) {
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l3 = t8;
    } else {
        gm_toe5fmr3vvf4d t9 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l4) + 8));
        gm_l2 = t9;
        {
            gm_b16_8 t10 = gm_l0;
            gm_toe5fmr3vvf4d t11 = gm_l2;
            gm_b16_8 t12 = gm_f_io_message_p7jbrea(t11);
            gm_t6j6smj7qoctu t13;
            GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t10);
            GM_ST(gm_b16_8, ((uint8_t *)&t13 + 16), t12);
            gm_b16_8 t14 = gm_f_format_04pispc((void *)NULL, cx, NULL, &t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t15);
            goto gm_fdone;
        }
    }
    {
        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t18 = gm_l3;
        uint64_t t19 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t20 = (uintptr_t)t18;
        if (t19 > t20 || t20 > (uintptr_t)t17) gm_trap_slice(t19, t20, t17, gm_srcbq9k9kvdokbf, 217, 12);
        uint64_t t21 = ((uintptr_t)t18) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
        gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t23);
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
inline __attribute__((aligned(4))) void gm_f_link_target_lkg20fb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_link_target_lkg20fb F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l1; /* buf */
    gm_toe5fmr3vvf4d gm_l2; /* e */
    uint64_t gm_l3; /* n */
    GM_STACK_CHECK(&F, 329u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_thf5kr0is9u9i gm_l4;
    {
        gm_b16_8 t2 = gm_f_make_2ip78bj_sso7d0d((void *)NULL, cx, NULL, ((uint64_t)4096ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kuohpul0pc6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l1 = t2;
    }
    gm_b16_8 t3 = gm_l0;
    gm_b16_8 t4 = gm_l1;
    gm_node *pn5 = gm_find(cx, 2126215853);
    if (!pn5) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 216, 10);
    gm_thf5kr0is9u9i t6;
    t6 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_b16_8, gm_b16_8))pn5->clauses[18])(pn5->env, pn5->hctx, pn5, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t6;
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t7) {
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        gm_l3 = t8;
    } else {
        gm_toe5fmr3vvf4d t9 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l4) + 8));
        gm_l2 = t9;
        {
            gm_b16_8 t10 = gm_l0;
            gm_toe5fmr3vvf4d t11 = gm_l2;
            gm_b16_8 t12 = gm_f_io_message_p7jbrea(t11);
            gm_t6j6smj7qoctu t13;
            GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t10);
            GM_ST(gm_b16_8, ((uint8_t *)&t13 + 16), t12);
            gm_b16_8 t14 = gm_f_format_04pispc_sso7d0d((void *)NULL, cx, NULL, &t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t15);
            goto gm_fdone;
        }
    }
    {
        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t18 = gm_l3;
        uint64_t t19 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t20 = (uintptr_t)t18;
        if (t19 > t20 || t20 > (uintptr_t)t17) gm_trap_slice(t19, t20, t17, gm_srcbq9k9kvdokbf, 217, 12);
        uint64_t t21 = ((uintptr_t)t18) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
        gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t23);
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
inline __attribute__((aligned(4))) void gm_f_list_refs_j3is1o5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_list_refs_j3is1o5 F;
    gm_b16_8 gm_l0; /* db */
    gm_b16_8 gm_l2; /* out */
    gm_b16_8 gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 729u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3ujhu6qph7de gm_l5;
    {
        gm_b16_8 t3;
        GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sghautilepqio));
        GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sns2lv549pkqt));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(52));
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sp4l42tpo6btg));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(10));
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_svk1fq3llqdta));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(9));
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_s91ab3v9oinn7));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(10));
        gm_tjgkb0mi112kg t8;
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t3);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t4);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 32), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 48), t6);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 64), t7);
        F.l1 = t8;
    }
    {
        gm_b16_8 t9 = gm_l0;
        gm_th2lqbo77pvsc t10;
        GM_ST(uint8_t, (uint8_t *)&t10 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t10 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t10), t9);
        ((uint8_t *)&t10)[16] = 1;
        void * t11 = (void *)((uint8_t *)&F.l1);
        uint64_t t12 = ((uintptr_t)((uint64_t)5ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(((uint8_t *)t11 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(t12));
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
        gm_b16_8 t15 = gm_f_empty_slice_5nn7ph0();
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
        gm_f_git_uu8ibkt((void *)&gm_l5, (void *)NULL, cx, NULL, &t10, t14, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t17) {
    } else {
        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
        memset(&(*(gm_tv61mo81rn7eb *)gm_out), 0, sizeof (*(gm_tv61mo81rn7eb *)gm_out));
        ((uint8_t *)&(*(gm_tv61mo81rn7eb *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tv61mo81rn7eb *)gm_out) + 8), t18);
        goto gm_fdone;
    }
    gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
    gm_l2 = t19;
    {
        gm_trqfvmjtt4sij t20;
        gm_f_list_8nlen85((void *)&t20, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t21;
        gm_f_list_8nlen85((void *)&t21, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_th2lqbo77pvsc t22;
        memset(&t22, 0, sizeof t22);
        gm_tmf08dt0mom0q t23;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t23 + 0), t20);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t23 + 40), t21);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t23 + 80), t22);
        F.l3 = t23;
    }
    gm_b16_8 t24 = gm_l2;
    gm_l4 = t24;
    {
        gm_node wn25 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hla29ksgbbgu, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t28 = gm_l4;
        gm_b0_1 t29 = gm_f_lines_9uns0k2_s8f9sfj((void *)NULL, (&wn25), NULL, t28);
        if (gm_unw.kind) {
            goto gm_ll27;
        }
    }
    goto gm_ls30;
gm_ll27:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we26; }
    goto gm_lad;
gm_ls30:;
gm_lb1:;
we26:;
    {
        gm_tmf08dt0mom0q t31 = GM_LD(gm_tmf08dt0mom0q, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tv61mo81rn7eb *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tv61mo81rn7eb *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tv61mo81rn7eb *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tv61mo81rn7eb *)gm_out))[0] = 0;
        GM_ST(gm_tmf08dt0mom0q, ((uint8_t *)&(*(gm_tv61mo81rn7eb *)gm_out) + 8), t31);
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
inline __attribute__((aligned(4))) void gm_f_list_refs_j3is1o5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_list_refs_j3is1o5 F;
    gm_b16_8 gm_l0; /* db */
    gm_b16_8 gm_l2; /* out */
    gm_b16_8 gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 729u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3ujhu6qph7de gm_l5;
    {
        gm_b16_8 t3;
        GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sghautilepqio));
        GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sns2lv549pkqt));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(52));
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sp4l42tpo6btg));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(10));
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_svk1fq3llqdta));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(9));
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_s91ab3v9oinn7));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(10));
        gm_tjgkb0mi112kg t8;
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t3);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t4);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 32), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 48), t6);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 64), t7);
        F.l1 = t8;
    }
    {
        gm_b16_8 t9 = gm_l0;
        gm_th2lqbo77pvsc t10;
        GM_ST(uint8_t, (uint8_t *)&t10 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t10 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t10), t9);
        ((uint8_t *)&t10)[16] = 1;
        void * t11 = (void *)((uint8_t *)&F.l1);
        uint64_t t12 = ((uintptr_t)((uint64_t)5ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(((uint8_t *)t11 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(t12));
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
        gm_b16_8 t15 = gm_f_empty_slice_5nn7ph0();
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
        gm_f_git_uu8ibkt_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, &t10, t14, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t17) {
    } else {
        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
        memset(&(*(gm_tv61mo81rn7eb *)gm_out), 0, sizeof (*(gm_tv61mo81rn7eb *)gm_out));
        ((uint8_t *)&(*(gm_tv61mo81rn7eb *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tv61mo81rn7eb *)gm_out) + 8), t18);
        goto gm_fdone;
    }
    gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
    gm_l2 = t19;
    {
        gm_trqfvmjtt4sij t20;
        gm_f_list_8nlen85_sso7d0d((void *)&t20, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t21;
        gm_f_list_8nlen85_sso7d0d((void *)&t21, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_th2lqbo77pvsc t22;
        memset(&t22, 0, sizeof t22);
        gm_tmf08dt0mom0q t23;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t23 + 0), t20);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t23 + 40), t21);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t23 + 80), t22);
        F.l3 = t23;
    }
    gm_b16_8 t24 = gm_l2;
    gm_l4 = t24;
    {
        gm_node wn25 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hla29ksgbbgu_sso7d0d, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t28 = gm_l4;
        gm_b0_1 t29 = gm_f_lines_9uns0k2_s31bjt1((void *)NULL, (&wn25), NULL, t28);
        if (gm_unw.kind) {
            goto gm_ll27;
        }
    }
    goto gm_ls30;
gm_ll27:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we26; }
    goto gm_lad;
gm_ls30:;
gm_lb1:;
we26:;
    {
        gm_tmf08dt0mom0q t31 = GM_LD(gm_tmf08dt0mom0q, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tv61mo81rn7eb *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tv61mo81rn7eb *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tv61mo81rn7eb *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tv61mo81rn7eb *)gm_out))[0] = 0;
        GM_ST(gm_tmf08dt0mom0q, ((uint8_t *)&(*(gm_tv61mo81rn7eb *)gm_out) + 8), t31);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_make_read_only_a29eok8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_make_read_only_a29eok8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_make_writable_6uascrq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_make_writable_6uascrq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mark_used_5dtkpil(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_mark_used_5dtkpil F;
    gm_b16_8 gm_l0; /* dir */
    gm_b16_8 gm_l1; /* p */
    gm_tm98ap4112hee gm_l2; /* f */
    GM_STACK_CHECK(&F, 179u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t62ebbi2i5rkd gm_l3;
    gm_b16_8 t4 = gm_l0;
    gm_b16_8 t5 = gm_f_stamp_of_li2ggn0((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t5;
    {
        {
            gm_b16_8 t6 = gm_l1;
            gm_t4q2b5ibsrdik t7;
            GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 1), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 2), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 3), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 4), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 5), ((uint8_t)0));
            gm_node *pn8 = gm_find(cx, 2126215853);
            if (!pn8) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 462, 13);
            gm_t62ebbi2i5rkd t9;
            t9 = ((gm_t62ebbi2i5rkd (*)(void *, gm_node *, gm_node *, gm_b16_8, gm_t4q2b5ibsrdik))pn8->clauses[0])(pn8->env, pn8->hctx, pn8, t6, t7);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t9;
            uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
            if (!t10) {
                goto gm_lb2;
            }
            gm_tm98ap4112hee t11 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)&gm_l3) + 8));
            gm_l2 = t11;
            gm_tm98ap4112hee t12 = gm_l2;
            gm_node *pn13 = gm_find(cx, 2126215853);
            if (!pn13) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 463, 9);
            gm_b0_1 t14;
            t14 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn13->clauses[1])(pn13->env, pn13->hctx, pn13, t12);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t15 = gm_l1;
    gm_node *pn16 = gm_find(cx, 1579066750);
    if (!pn16) gm_trap("no handler installed for effect `Clock`", gm_srcbq9k9kvdokbf, 465, 28);
    int64_t t17;
    t17 = ((int64_t (*)(void *, gm_node *, gm_node *))pn16->clauses[1])(pn16->env, pn16->hctx, pn16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_node *pn18 = gm_find(cx, 2126215853);
    if (!pn18) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 465, 9);
    gm_ttln0d0hd70en t19;
    t19 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_b16_8, int64_t))pn18->clauses[21])(pn18->env, pn18->hctx, pn18, t15, t17);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mark_used_5dtkpil_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_mark_used_5dtkpil F;
    gm_b16_8 gm_l0; /* dir */
    gm_b16_8 gm_l1; /* p */
    gm_tm98ap4112hee gm_l2; /* f */
    GM_STACK_CHECK(&F, 179u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t62ebbi2i5rkd gm_l3;
    gm_b16_8 t4 = gm_l0;
    gm_b16_8 t5 = gm_f_stamp_of_li2ggn0_sso7d0d((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t5;
    {
        {
            gm_b16_8 t6 = gm_l1;
            gm_t4q2b5ibsrdik t7;
            GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 1), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 2), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 3), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 4), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 5), ((uint8_t)0));
            gm_node *pn8 = gm_find(cx, 2126215853);
            if (!pn8) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 462, 13);
            gm_t62ebbi2i5rkd t9;
            t9 = ((gm_t62ebbi2i5rkd (*)(void *, gm_node *, gm_node *, gm_b16_8, gm_t4q2b5ibsrdik))pn8->clauses[0])(pn8->env, pn8->hctx, pn8, t6, t7);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t9;
            uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
            if (!t10) {
                goto gm_lb2;
            }
            gm_tm98ap4112hee t11 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)&gm_l3) + 8));
            gm_l2 = t11;
            gm_tm98ap4112hee t12 = gm_l2;
            gm_node *pn13 = gm_find(cx, 2126215853);
            if (!pn13) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 463, 9);
            gm_b0_1 t14;
            t14 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn13->clauses[1])(pn13->env, pn13->hctx, pn13, t12);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t15 = gm_l1;
    gm_node *pn16 = gm_find(cx, 1579066750);
    if (!pn16) gm_trap("no handler installed for effect `Clock`", gm_srcbq9k9kvdokbf, 465, 28);
    int64_t t17;
    t17 = ((int64_t (*)(void *, gm_node *, gm_node *))pn16->clauses[1])(pn16->env, pn16->hctx, pn16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_node *pn18 = gm_find(cx, 2126215853);
    if (!pn18) gm_trap("no handler installed for effect `Fs`", gm_srcbq9k9kvdokbf, 465, 9);
    gm_ttln0d0hd70en t19;
    t19 = ((gm_ttln0d0hd70en (*)(void *, gm_node *, gm_node *, gm_b16_8, int64_t))pn18->clauses[21])(pn18->env, pn18->hctx, pn18, t15, t17);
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
inline __attribute__((aligned(4))) uint8_t gm_f_on_scope_path_cqfi2g2(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_on_scope_path_cqfi2g2 F;
    gm_b16_8 gm_l0; /* at */
    gm_b16_8 gm_l1; /* scopes */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 231u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    gm_b16_8 t7 = gm_l1;
    gm_l2 = t7;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l3;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t13 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t11) + (uintptr_t)t13 * 40), 40);
                        gm_b16_8 t14 = gm_l0;
                        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
                        uint8_t t17 = gm_f_has_prefix_mjtt9e0(t14, t16);
                        if (t17) {
                            gm_l5 = ((uint8_t)1);
                        } else {
                            gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
                            gm_b16_8 t20 = gm_l0;
                            uint8_t t21 = gm_f_has_prefix_mjtt9e0(t19, t20);
                            gm_l5 = t21;
                        }
                        uint8_t t22 = gm_l5;
                        if (t22) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 321, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t23 = gm_l3;
            uint64_t t24 = (uint64_t)((uint64_t)t23 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t24;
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
inline __attribute__((aligned(4))) void gm_f_path_names_j9i34l1(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_path_names_j9i34l1 F;
    gm_b16_8 gm_l0; /* p */
    gm_b16_8 gm_l2; /* <tmp> */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t3;
        gm_f_list_epvducg((void *)&t3, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t3;
    }
    gm_b16_8 t4 = gm_l0;
    gm_l2 = t4;
    {
        gm_node wn5 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlnpsk6nk0it, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t8 = gm_l2;
        gm_b16_8 t9;
        GM_ST(void *, (uint8_t *)&t9, (void *)(gm_st3ja0nqi37bv));
        GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(1));
        gm_b0_1 t10 = gm_f_split_obtinjv_s4ph4vg((void *)NULL, (&wn5), NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_ll7;
        }
    }
    goto gm_ls11;
gm_ll7:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we6; }
    goto gm_lad;
gm_ls11:;
gm_lb1:;
we6:;
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) void gm_f_path_names_j9i34l1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_path_names_j9i34l1 F;
    gm_b16_8 gm_l0; /* p */
    gm_b16_8 gm_l2; /* <tmp> */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t3;
        gm_f_list_epvducg_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t3;
    }
    gm_b16_8 t4 = gm_l0;
    gm_l2 = t4;
    {
        gm_node wn5 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlnpsk6nk0it_sso7d0d, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t8 = gm_l2;
        gm_b16_8 t9;
        GM_ST(void *, (uint8_t *)&t9, (void *)(gm_st3ja0nqi37bv));
        GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(1));
        gm_b0_1 t10 = gm_f_split_obtinjv_s5rkise((void *)NULL, (&wn5), NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_ll7;
        }
    }
    goto gm_ls11;
gm_ll7:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we6; }
    goto gm_lad;
gm_ls11:;
gm_lb1:;
we6:;
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) void gm_f_remote_tags_rssa7s7(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_remote_tags_rssa7s7 F;
    gm_b16_8 gm_l0; /* url */
    gm_b0_8 gm_l2; /* <temporary array> */
    gm_b16_8 gm_l3; /* e */
    gm_b16_8 gm_l4; /* out */
    gm_b16_8 gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 593u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3ujhu6qph7de gm_l7;
    {
        gm_b16_8 t3;
        GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr7sfbbsona7q));
        GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_srvc4tdn4aqfv));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(6));
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_s9ok67plsnbj1));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(6));
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_s9pknf9g05okt));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(2));
        gm_b16_8 t7 = gm_l0;
        gm_tjgkb0mi112kg t8;
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t3);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t4);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 32), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 48), t6);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 64), t7);
        F.l1 = t8;
    }
    {
        gm_th2lqbo77pvsc t9;
        memset(&t9, 0, sizeof t9);
        void * t10 = (void *)((uint8_t *)&F.l1);
        uint64_t t11 = ((uintptr_t)((uint64_t)5ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(((uint8_t *)t10 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(t11));
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
        void * t14 = (void *)((uint8_t *)&gm_l2);
        uint64_t t15 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(((uint8_t *)t14 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(t15));
        gm_f_git_uu8ibkt((void *)&gm_l7, (void *)NULL, cx, NULL, &t9, t13, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t17) {
        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
        gm_l4 = t18;
    } else {
        gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
        gm_l3 = t19;
        {
            gm_b16_8 t20 = gm_l0;
            gm_b16_8 t21 = gm_l3;
            gm_t6j6smj7qoctu t22;
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t20);
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 16), t21);
            gm_b16_8 t23 = gm_f_format_cibac8a((void *)NULL, cx, NULL, &t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t470aqkia5212 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t470aqkia5212 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t470aqkia5212 *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t470aqkia5212 *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t470aqkia5212 *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t470aqkia5212 *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t470aqkia5212 *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t470aqkia5212 *)gm_out) + 8), t24);
            goto gm_fdone;
        }
    }
    {
        gm_trqfvmjtt4sij t25;
        gm_f_list_epvducg((void *)&t25, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t25;
    }
    gm_b16_8 t26 = gm_l4;
    gm_l6 = t26;
    {
        gm_node wn27 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlusqsd00u9k, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t30 = gm_l6;
        gm_b0_1 t31 = gm_f_lines_9uns0k2_samvo8i((void *)NULL, (&wn27), NULL, t30);
        if (gm_unw.kind) {
            goto gm_ll29;
        }
    }
    goto gm_ls32;
gm_ll29:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
    gm_unw.kind = GM_NONE; goto we28; }
    goto gm_lad;
gm_ls32:;
gm_lb1:;
we28:;
    {
        gm_trqfvmjtt4sij t33 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t470aqkia5212 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t470aqkia5212 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t470aqkia5212 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t470aqkia5212 *)gm_out))[0] = 0;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t470aqkia5212 *)gm_out) + 8), t33);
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
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_tree_rp98g1s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_tree_rp98g1s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_repo_dir_name_6927pg7(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_repo_dir_name_6927pg7 F;
    gm_b16_8 gm_l0; /* url */
    gm_b16_8 gm_l1; /* last */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* found */
    uint64_t gm_l4; /* j */
    gm_b16_8 gm_l5; /* clean */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* k */
    uint8_t gm_l9; /* c */
    uint8_t gm_l10; /* <tmp> */
    uint8_t gm_l11; /* <tmp> */
    uint8_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* start */
    GM_STACK_CHECK(&F, 890u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l14;
    gm_tf5srh4mp4b3i gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    gm_b16_8 gm_l23;
    gm_b16_8 t16;
    GM_ST(void *, (uint8_t *)&t16, (void *)(gm_s433110cvrv0u));
    GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(4));
    gm_l1 = t16;
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l2 = t17;
    gm_l3 = ((uint8_t)0);
    {
        for (;;) {
            uint64_t t18 = gm_l2;
            uint8_t t19 = (t18 > ((uint64_t)0ULL));
            if (!t19) {
                goto gm_lb1;
            }
            uint8_t t20 = gm_l3;
            uint8_t t21 = (uint8_t)!t20;
            if (!t21) {
                goto gm_lb1;
            }
            {
                uint64_t t22 = gm_l2;
                gm_l4 = t22;
                {
                    for (;;) {
                        uint64_t t23 = gm_l4;
                        uint8_t t24 = (t23 > ((uint64_t)0ULL));
                        if (!t24) {
                            goto gm_lb4;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t27 = gm_l4;
                        uint64_t x30 = t27;
                        uint64_t r28 = (uint64_t)(x30 - ((uint64_t)1ULL)); bool o29 = r28 > x30;
                        if (o29) gm_trap("integer overflow in `-`", gm_srcbq9k9kvdokbf, 27, 29);
                        uint64_t t31 = r28;
                        if ((uintptr_t)t31 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t31, t26, gm_srcbq9k9kvdokbf, 27, 25);
                        uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t25) + (uintptr_t)t31 * 1));
                        gm_tqs5p4n2tq19v t33;
                        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)47ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t33 + 1), ((uint8_t)58ULL));
                        uint8_t t34 = 0;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t33) + 0, ((uint8_t *)&t32))) t34 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t33) + 1, ((uint8_t *)&t32))) t34 = 1;
                        uint8_t t35 = (uint8_t)(!t34);
                        if (!t35) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t36 = gm_l4;
                            uint64_t x39 = t36;
                            uint64_t r37 = (uint64_t)(x39 - ((uint64_t)1ULL)); bool o38 = r37 > x39;
                            if (o38) gm_trap("integer overflow in `-`", gm_srcbq9k9kvdokbf, 27, 56);
                            uint64_t t40 = r37;
                            gm_l4 = t40;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t41 = gm_l4;
                uint64_t t42 = gm_l2;
                uint8_t t43 = (t41 < t42);
                if (t43) {
                    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t46 = gm_l4;
                    uint64_t t47 = gm_l2;
                    uint64_t t48 = (uintptr_t)t46;
                    uint64_t t49 = (uintptr_t)t47;
                    if (t48 > t49 || t49 > (uintptr_t)t45) gm_trap_slice(t48, t49, t45, gm_srcbq9k9kvdokbf, 29, 20);
                    uint64_t t50 = ((uintptr_t)t47) - (uintptr_t)t46;
                    gm_b16_8 t51;
                    GM_ST(void *, (uint8_t *)&t51, (void *)(((uint8_t *)t44 + (uintptr_t)t46 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(t50));
                    gm_l1 = t51;
                    gm_l3 = ((uint8_t)1);
                }
                uint64_t t52 = gm_l4;
                uint8_t t53 = (t52 > ((uint64_t)0ULL));
                if (t53) {
                    uint64_t t54 = gm_l4;
                    uint64_t x57 = t54;
                    uint64_t r55 = (uint64_t)(x57 - ((uint64_t)1ULL)); bool o56 = r55 > x57;
                    if (o56) gm_trap("integer overflow in `-`", gm_srcbq9k9kvdokbf, 32, 25);
                    uint64_t t58 = r55;
                    gm_l14 = t58;
                } else {
                    gm_l14 = ((uint64_t)0ULL);
                }
                uint64_t t59 = gm_l14;
                gm_l2 = t59;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t61 = gm_f_make_2ip78bj((void *)NULL, cx, NULL, t60, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kbhckstt7he)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t61;
    }
    gm_b16_8 t62 = gm_l1;
    gm_l6 = t62;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t63 = gm_l7;
            uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t65 = (t63 < t64);
            if (!t65) {
                goto gm_lb7;
            }
            {
                uint64_t t66 = gm_l7;
                void * t67 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t69 = gm_l7;
                uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)t67) + (uintptr_t)t69 * 1));
                gm_tf5srh4mp4b3i t71;
                GM_ST(uint8_t, (uint8_t *)&t71 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t71 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t71 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t71 + 0), t66);
                GM_ST(uint8_t, ((uint8_t *)&t71 + 8), t70);
                gm_l15 = t71;
                {
                    {
                        uint64_t t72 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                        gm_l8 = t72;
                        uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 8));
                        gm_l9 = t73;
                        void * t74 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t76 = gm_l8;
                        if ((uintptr_t)t76 >= (uintptr_t)(t75)) gm_trap_index((uintptr_t)t76, t75, gm_srcbq9k9kvdokbf, 36, 9);
                        uint8_t t77 = gm_l9;
                        gm_l10 = t77;
                        uint8_t t78 = gm_l10;
                        uint8_t t79 = (((uint8_t)97ULL) <= t78);
                        if (t79) {
                            uint8_t t80 = gm_l10;
                            uint8_t t81 = (t80 <= ((uint8_t)122ULL));
                            gm_l20 = t81;
                        } else {
                            gm_l20 = ((uint8_t)0);
                        }
                        uint8_t t82 = gm_l20;
                        if (t82) {
                            gm_l19 = ((uint8_t)1);
                        } else {
                            uint8_t t83 = gm_l9;
                            gm_l11 = t83;
                            uint8_t t84 = gm_l11;
                            uint8_t t85 = (((uint8_t)65ULL) <= t84);
                            if (t85) {
                                uint8_t t86 = gm_l11;
                                uint8_t t87 = (t86 <= ((uint8_t)90ULL));
                                gm_l21 = t87;
                            } else {
                                gm_l21 = ((uint8_t)0);
                            }
                            uint8_t t88 = gm_l21;
                            gm_l19 = t88;
                        }
                        uint8_t t89 = gm_l19;
                        if (t89) {
                            gm_l18 = ((uint8_t)1);
                        } else {
                            uint8_t t90 = gm_l9;
                            gm_l12 = t90;
                            uint8_t t91 = gm_l12;
                            uint8_t t92 = (((uint8_t)48ULL) <= t91);
                            if (t92) {
                                uint8_t t93 = gm_l12;
                                uint8_t t94 = (t93 <= ((uint8_t)57ULL));
                                gm_l22 = t94;
                            } else {
                                gm_l22 = ((uint8_t)0);
                            }
                            uint8_t t95 = gm_l22;
                            gm_l18 = t95;
                        }
                        uint8_t t96 = gm_l18;
                        if (t96) {
                            gm_l17 = ((uint8_t)1);
                        } else {
                            uint8_t t97 = gm_l9;
                            gm_toh0ootodhjue t98;
                            GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)45ULL));
                            GM_ST(uint8_t, ((uint8_t *)&t98 + 1), ((uint8_t)95ULL));
                            GM_ST(uint8_t, ((uint8_t *)&t98 + 2), ((uint8_t)46ULL));
                            uint8_t t99 = 0;
                            if (gm_eqjmccqdb90f(((uint8_t *)&t98) + 0, ((uint8_t *)&t97))) t99 = 1;
                            if (gm_eqjmccqdb90f(((uint8_t *)&t98) + 1, ((uint8_t *)&t97))) t99 = 1;
                            if (gm_eqjmccqdb90f(((uint8_t *)&t98) + 2, ((uint8_t *)&t97))) t99 = 1;
                            uint8_t t100 = (uint8_t)(t99);
                            gm_l17 = t100;
                        }
                        uint8_t t101 = gm_l17;
                        if (t101) {
                            uint8_t t102 = gm_l9;
                            gm_l16 = t102;
                        } else {
                            gm_l16 = ((uint8_t)95ULL);
                        }
                        uint8_t t103 = gm_l16;
                        GM_ST(uint8_t, (((uint8_t *)t74) + (uintptr_t)t76 * 1), t103);
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 35, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t104 = gm_l7;
            uint64_t t105 = (uint64_t)((uint64_t)t104 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t105;
        }
    }
gm_lb7:;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t106 = gm_l13;
            uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t108 = (t106 < t107);
            if (!t108) {
                goto gm_lb12;
            }
            void * t109 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint64_t t111 = gm_l13;
            uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)t109) + (uintptr_t)t111 * 1));
            uint8_t t113 = ((t112 == ((uint8_t)46ULL)));
            if (!t113) {
                goto gm_lb12;
            }
            {
                uint64_t t114 = gm_l13;
                uint64_t r115; bool o116 = __builtin_add_overflow(t114, ((uint64_t)1ULL), &r115);
                if (o116) gm_trap("integer overflow in `+`", gm_srcbq9k9kvdokbf, 39, 55);
                uint64_t t117 = r115;
                gm_l13 = t117;
            }
gm_lb14:;
        }
    }
gm_lb12:;
    {
        void * t118 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t120 = gm_l13;
        uint64_t t121 = (uintptr_t)t120;
        uint64_t t122 = (uintptr_t)t119;
        if (t121 > t122 || t122 > (uintptr_t)t119) gm_trap_slice(t121, t122, t119, gm_srcbq9k9kvdokbf, 40, 32);
        uint64_t t123 = ((uintptr_t)t119) - (uintptr_t)t120;
        gm_b16_8 t124;
        GM_ST(void *, (uint8_t *)&t124, (void *)(((uint8_t *)t118 + (uintptr_t)t120 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t124 + 8, (uintptr_t)(t123));
        gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&t124));
        gm_b16_8 t126 = gm_l0;
        gm_b16_8 t127 = gm_f_sha256_hex_4vhcm7o((void *)NULL, cx, NULL, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l23 = t127;
        void * t128 = GM_LD(void *, ((uint8_t *)&gm_l23));
        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
        uint64_t t130 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t131 = (uintptr_t)((uint64_t)16ULL);
        if (t130 > t131 || t131 > (uintptr_t)t129) gm_trap_slice(t130, t131, t129, gm_srcbq9k9kvdokbf, 40, 49);
        uint64_t t132 = ((uintptr_t)((uint64_t)16ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t133;
        GM_ST(void *, (uint8_t *)&t133, (void *)(((uint8_t *)t128 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(t132));
        gm_t6j6smj7qoctu t134;
        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 0), t125);
        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 16), t133);
        gm_b16_8 t135 = gm_f_format_c31q7f8((void *)NULL, cx, NULL, &t134);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&t135));
        F.ret = t136;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_repo_dir_name_6927pg7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_repo_dir_name_6927pg7 F;
    gm_b16_8 gm_l0; /* url */
    gm_b16_8 gm_l1; /* last */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* found */
    uint64_t gm_l4; /* j */
    gm_b16_8 gm_l5; /* clean */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* k */
    uint8_t gm_l9; /* c */
    uint8_t gm_l10; /* <tmp> */
    uint8_t gm_l11; /* <tmp> */
    uint8_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* start */
    GM_STACK_CHECK(&F, 890u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l14;
    gm_tf5srh4mp4b3i gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    gm_b16_8 gm_l23;
    gm_b16_8 t16;
    GM_ST(void *, (uint8_t *)&t16, (void *)(gm_s433110cvrv0u));
    GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(4));
    gm_l1 = t16;
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l2 = t17;
    gm_l3 = ((uint8_t)0);
    {
        for (;;) {
            uint64_t t18 = gm_l2;
            uint8_t t19 = (t18 > ((uint64_t)0ULL));
            if (!t19) {
                goto gm_lb1;
            }
            uint8_t t20 = gm_l3;
            uint8_t t21 = (uint8_t)!t20;
            if (!t21) {
                goto gm_lb1;
            }
            {
                uint64_t t22 = gm_l2;
                gm_l4 = t22;
                {
                    for (;;) {
                        uint64_t t23 = gm_l4;
                        uint8_t t24 = (t23 > ((uint64_t)0ULL));
                        if (!t24) {
                            goto gm_lb4;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t27 = gm_l4;
                        uint64_t x30 = t27;
                        uint64_t r28 = (uint64_t)(x30 - ((uint64_t)1ULL)); bool o29 = r28 > x30;
                        if (o29) gm_trap("integer overflow in `-`", gm_srcbq9k9kvdokbf, 27, 29);
                        uint64_t t31 = r28;
                        if ((uintptr_t)t31 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t31, t26, gm_srcbq9k9kvdokbf, 27, 25);
                        uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t25) + (uintptr_t)t31 * 1));
                        gm_tqs5p4n2tq19v t33;
                        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)47ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t33 + 1), ((uint8_t)58ULL));
                        uint8_t t34 = 0;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t33) + 0, ((uint8_t *)&t32))) t34 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t33) + 1, ((uint8_t *)&t32))) t34 = 1;
                        uint8_t t35 = (uint8_t)(!t34);
                        if (!t35) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t36 = gm_l4;
                            uint64_t x39 = t36;
                            uint64_t r37 = (uint64_t)(x39 - ((uint64_t)1ULL)); bool o38 = r37 > x39;
                            if (o38) gm_trap("integer overflow in `-`", gm_srcbq9k9kvdokbf, 27, 56);
                            uint64_t t40 = r37;
                            gm_l4 = t40;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t41 = gm_l4;
                uint64_t t42 = gm_l2;
                uint8_t t43 = (t41 < t42);
                if (t43) {
                    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t46 = gm_l4;
                    uint64_t t47 = gm_l2;
                    uint64_t t48 = (uintptr_t)t46;
                    uint64_t t49 = (uintptr_t)t47;
                    if (t48 > t49 || t49 > (uintptr_t)t45) gm_trap_slice(t48, t49, t45, gm_srcbq9k9kvdokbf, 29, 20);
                    uint64_t t50 = ((uintptr_t)t47) - (uintptr_t)t46;
                    gm_b16_8 t51;
                    GM_ST(void *, (uint8_t *)&t51, (void *)(((uint8_t *)t44 + (uintptr_t)t46 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(t50));
                    gm_l1 = t51;
                    gm_l3 = ((uint8_t)1);
                }
                uint64_t t52 = gm_l4;
                uint8_t t53 = (t52 > ((uint64_t)0ULL));
                if (t53) {
                    uint64_t t54 = gm_l4;
                    uint64_t x57 = t54;
                    uint64_t r55 = (uint64_t)(x57 - ((uint64_t)1ULL)); bool o56 = r55 > x57;
                    if (o56) gm_trap("integer overflow in `-`", gm_srcbq9k9kvdokbf, 32, 25);
                    uint64_t t58 = r55;
                    gm_l14 = t58;
                } else {
                    gm_l14 = ((uint64_t)0ULL);
                }
                uint64_t t59 = gm_l14;
                gm_l2 = t59;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t61 = gm_f_make_2ip78bj_sso7d0d((void *)NULL, cx, NULL, t60, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kbhckstt7he)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t61;
    }
    gm_b16_8 t62 = gm_l1;
    gm_l6 = t62;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t63 = gm_l7;
            uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t65 = (t63 < t64);
            if (!t65) {
                goto gm_lb7;
            }
            {
                uint64_t t66 = gm_l7;
                void * t67 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t69 = gm_l7;
                uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)t67) + (uintptr_t)t69 * 1));
                gm_tf5srh4mp4b3i t71;
                GM_ST(uint8_t, (uint8_t *)&t71 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t71 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t71 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t71 + 0), t66);
                GM_ST(uint8_t, ((uint8_t *)&t71 + 8), t70);
                gm_l15 = t71;
                {
                    {
                        uint64_t t72 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                        gm_l8 = t72;
                        uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 8));
                        gm_l9 = t73;
                        void * t74 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t76 = gm_l8;
                        if ((uintptr_t)t76 >= (uintptr_t)(t75)) gm_trap_index((uintptr_t)t76, t75, gm_srcbq9k9kvdokbf, 36, 9);
                        uint8_t t77 = gm_l9;
                        gm_l10 = t77;
                        uint8_t t78 = gm_l10;
                        uint8_t t79 = (((uint8_t)97ULL) <= t78);
                        if (t79) {
                            uint8_t t80 = gm_l10;
                            uint8_t t81 = (t80 <= ((uint8_t)122ULL));
                            gm_l20 = t81;
                        } else {
                            gm_l20 = ((uint8_t)0);
                        }
                        uint8_t t82 = gm_l20;
                        if (t82) {
                            gm_l19 = ((uint8_t)1);
                        } else {
                            uint8_t t83 = gm_l9;
                            gm_l11 = t83;
                            uint8_t t84 = gm_l11;
                            uint8_t t85 = (((uint8_t)65ULL) <= t84);
                            if (t85) {
                                uint8_t t86 = gm_l11;
                                uint8_t t87 = (t86 <= ((uint8_t)90ULL));
                                gm_l21 = t87;
                            } else {
                                gm_l21 = ((uint8_t)0);
                            }
                            uint8_t t88 = gm_l21;
                            gm_l19 = t88;
                        }
                        uint8_t t89 = gm_l19;
                        if (t89) {
                            gm_l18 = ((uint8_t)1);
                        } else {
                            uint8_t t90 = gm_l9;
                            gm_l12 = t90;
                            uint8_t t91 = gm_l12;
                            uint8_t t92 = (((uint8_t)48ULL) <= t91);
                            if (t92) {
                                uint8_t t93 = gm_l12;
                                uint8_t t94 = (t93 <= ((uint8_t)57ULL));
                                gm_l22 = t94;
                            } else {
                                gm_l22 = ((uint8_t)0);
                            }
                            uint8_t t95 = gm_l22;
                            gm_l18 = t95;
                        }
                        uint8_t t96 = gm_l18;
                        if (t96) {
                            gm_l17 = ((uint8_t)1);
                        } else {
                            uint8_t t97 = gm_l9;
                            gm_toh0ootodhjue t98;
                            GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)45ULL));
                            GM_ST(uint8_t, ((uint8_t *)&t98 + 1), ((uint8_t)95ULL));
                            GM_ST(uint8_t, ((uint8_t *)&t98 + 2), ((uint8_t)46ULL));
                            uint8_t t99 = 0;
                            if (gm_eqjmccqdb90f(((uint8_t *)&t98) + 0, ((uint8_t *)&t97))) t99 = 1;
                            if (gm_eqjmccqdb90f(((uint8_t *)&t98) + 1, ((uint8_t *)&t97))) t99 = 1;
                            if (gm_eqjmccqdb90f(((uint8_t *)&t98) + 2, ((uint8_t *)&t97))) t99 = 1;
                            uint8_t t100 = (uint8_t)(t99);
                            gm_l17 = t100;
                        }
                        uint8_t t101 = gm_l17;
                        if (t101) {
                            uint8_t t102 = gm_l9;
                            gm_l16 = t102;
                        } else {
                            gm_l16 = ((uint8_t)95ULL);
                        }
                        uint8_t t103 = gm_l16;
                        GM_ST(uint8_t, (((uint8_t *)t74) + (uintptr_t)t76 * 1), t103);
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 35, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t104 = gm_l7;
            uint64_t t105 = (uint64_t)((uint64_t)t104 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t105;
        }
    }
gm_lb7:;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t106 = gm_l13;
            uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t108 = (t106 < t107);
            if (!t108) {
                goto gm_lb12;
            }
            void * t109 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint64_t t111 = gm_l13;
            uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)t109) + (uintptr_t)t111 * 1));
            uint8_t t113 = ((t112 == ((uint8_t)46ULL)));
            if (!t113) {
                goto gm_lb12;
            }
            {
                uint64_t t114 = gm_l13;
                uint64_t r115; bool o116 = __builtin_add_overflow(t114, ((uint64_t)1ULL), &r115);
                if (o116) gm_trap("integer overflow in `+`", gm_srcbq9k9kvdokbf, 39, 55);
                uint64_t t117 = r115;
                gm_l13 = t117;
            }
gm_lb14:;
        }
    }
gm_lb12:;
    {
        void * t118 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t120 = gm_l13;
        uint64_t t121 = (uintptr_t)t120;
        uint64_t t122 = (uintptr_t)t119;
        if (t121 > t122 || t122 > (uintptr_t)t119) gm_trap_slice(t121, t122, t119, gm_srcbq9k9kvdokbf, 40, 32);
        uint64_t t123 = ((uintptr_t)t119) - (uintptr_t)t120;
        gm_b16_8 t124;
        GM_ST(void *, (uint8_t *)&t124, (void *)(((uint8_t *)t118 + (uintptr_t)t120 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t124 + 8, (uintptr_t)(t123));
        gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&t124));
        gm_b16_8 t126 = gm_l0;
        gm_b16_8 t127 = gm_f_sha256_hex_4vhcm7o_sso7d0d((void *)NULL, cx, NULL, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l23 = t127;
        void * t128 = GM_LD(void *, ((uint8_t *)&gm_l23));
        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
        uint64_t t130 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t131 = (uintptr_t)((uint64_t)16ULL);
        if (t130 > t131 || t131 > (uintptr_t)t129) gm_trap_slice(t130, t131, t129, gm_srcbq9k9kvdokbf, 40, 49);
        uint64_t t132 = ((uintptr_t)((uint64_t)16ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t133;
        GM_ST(void *, (uint8_t *)&t133, (void *)(((uint8_t *)t128 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(t132));
        gm_t6j6smj7qoctu t134;
        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 0), t125);
        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 16), t133);
        gm_b16_8 t135 = gm_f_format_c31q7f8_sso7d0d((void *)NULL, cx, NULL, &t134);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&t135));
        F.ret = t136;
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
inline __attribute__((aligned(4))) uint8_t gm_f_resolve_within_c8j2tbk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, void * a4) {
    struct gm_fr_resolve_within_c8j2tbk F;
    void * gm_l0; /* at */
    gm_b16_8 gm_l1; /* target */
    gm_b16_8 gm_l2; /* entries */
    gm_b16_8 gm_l3; /* scopes */
    void * gm_l4; /* hops */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* c */
    gm_b16_8 gm_l8; /* next */
    GM_STACK_CHECK(&F, 682u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_trqfvmjtt4sij gm_l9;
    uint8_t gm_l10;
    gm_th2lqbo77pvsc gm_l11;
    gm_th2lqbo77pvsc gm_l12;
    gm_b16_8 t12 = gm_l1;
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_st3ja0nqi37bv));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(1));
    uint8_t t14 = gm_f_starts_with_6vvt01e(t12, t13);
    if (t14) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t15 = gm_l1;
    gm_f_path_names_j9i34l1((void *)&gm_l9, (void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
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
                        gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t20) + (uintptr_t)t22 * 16));
                        gm_l7 = t23;
                        gm_b16_8 t24 = gm_l7;
                        gm_b16_8 t25;
                        GM_ST(void *, (uint8_t *)&t25, (void *)(gm_snenkhfev166s));
                        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(2));
                        uint8_t t26 = (gm_eq0iqiubfm7e(((uint8_t *)&t24), ((uint8_t *)&t25)));
                        if (t26) {
                            void * t27 = gm_l0;
                            gm_f_pop_vr08sii((void *)&gm_l11, t27);
                            {
                                {
                                    uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
                                    if (t28) {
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
                                gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 344, 16);
                            }
gm_lb6:;
                            uint8_t t29 = gm_l10;
                            if (t29) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                        } else {
                            void * t30 = gm_l0;
                            gm_b16_8 t31 = gm_l7;
                            gm_b0_1 t32 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t30, t31);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t33 = gm_l0;
                            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)t33));
                            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
                            gm_b16_8 t36 = gm_l3;
                            uint8_t t37 = gm_f_on_scope_path_cqfi2g2(t35, t36);
                            uint8_t t38 = (uint8_t)!t37;
                            if (t38) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            {
                                {
                                    {
                                        gm_b16_8 t39 = gm_l2;
                                        void * t40 = gm_l0;
                                        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)t40));
                                        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
                                        gm_f_link_at_qflj1mk((void *)&gm_l12, (void *)NULL, cx, NULL, t39, t42);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                                    if (!t43) {
                                        goto gm_lb10;
                                    }
                                    gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                                    gm_l8 = t44;
                                    void * t45 = gm_l4;
                                    void * t46 = gm_l4;
                                    uint32_t t47 = GM_LD(uint32_t, ((uint8_t *)t46));
                                    uint32_t r48; bool o49 = __builtin_add_overflow(t47, ((uint32_t)1ULL), &r48);
                                    if (o49) gm_trap("integer overflow in `+`", gm_srcbq9k9kvdokbf, 349, 17);
                                    uint32_t t50 = r48;
                                    GM_ST(uint32_t, ((uint8_t *)t45), t50);
                                    void * t51 = gm_l4;
                                    uint32_t t52 = GM_LD(uint32_t, ((uint8_t *)t51));
                                    uint8_t t53 = (t52 > ((uint32_t)40ULL));
                                    if (t53) {
                                        F.ret = ((uint8_t)0);
                                        goto gm_fret;
                                    }
                                    {
                                        void * t54 = gm_l0;
                                        gm_th2lqbo77pvsc t55;
                                        gm_f_pop_vr08sii((void *)&t55, t54);
                                    }
                                    void * t56 = gm_l0;
                                    gm_b16_8 t57 = gm_l8;
                                    gm_b16_8 t58 = gm_l2;
                                    gm_b16_8 t59 = gm_l3;
                                    void * t60 = gm_l4;
                                    uint8_t t61 = gm_f_resolve_within_c8j2tbk((void *)NULL, cx, NULL, t56, t57, t58, t59, t60);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t62 = (uint8_t)!t61;
                                    if (t62) {
                                        F.ret = ((uint8_t)0);
                                        goto gm_fret;
                                    }
                                    goto gm_lb9;
                                }
gm_lb10:;
                            }
gm_lb9:;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 342, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t63 = gm_l6;
            uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t64;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_resolve_within_c8j2tbk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, void * a4) {
    struct gm_fr_resolve_within_c8j2tbk F;
    void * gm_l0; /* at */
    gm_b16_8 gm_l1; /* target */
    gm_b16_8 gm_l2; /* entries */
    gm_b16_8 gm_l3; /* scopes */
    void * gm_l4; /* hops */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* c */
    gm_b16_8 gm_l8; /* next */
    GM_STACK_CHECK(&F, 682u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_trqfvmjtt4sij gm_l9;
    uint8_t gm_l10;
    gm_th2lqbo77pvsc gm_l11;
    gm_th2lqbo77pvsc gm_l12;
    gm_b16_8 t12 = gm_l1;
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_st3ja0nqi37bv));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(1));
    uint8_t t14 = gm_f_starts_with_6vvt01e(t12, t13);
    if (t14) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t15 = gm_l1;
    gm_f_path_names_j9i34l1_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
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
                        gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t20) + (uintptr_t)t22 * 16));
                        gm_l7 = t23;
                        gm_b16_8 t24 = gm_l7;
                        gm_b16_8 t25;
                        GM_ST(void *, (uint8_t *)&t25, (void *)(gm_snenkhfev166s));
                        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(2));
                        uint8_t t26 = (gm_eq0iqiubfm7e(((uint8_t *)&t24), ((uint8_t *)&t25)));
                        if (t26) {
                            void * t27 = gm_l0;
                            gm_f_pop_vr08sii((void *)&gm_l11, t27);
                            {
                                {
                                    uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
                                    if (t28) {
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
                                gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 344, 16);
                            }
gm_lb6:;
                            uint8_t t29 = gm_l10;
                            if (t29) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                        } else {
                            void * t30 = gm_l0;
                            gm_b16_8 t31 = gm_l7;
                            gm_b0_1 t32 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t30, t31);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t33 = gm_l0;
                            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)t33));
                            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
                            gm_b16_8 t36 = gm_l3;
                            uint8_t t37 = gm_f_on_scope_path_cqfi2g2(t35, t36);
                            uint8_t t38 = (uint8_t)!t37;
                            if (t38) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            {
                                {
                                    {
                                        gm_b16_8 t39 = gm_l2;
                                        void * t40 = gm_l0;
                                        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)t40));
                                        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
                                        gm_f_link_at_qflj1mk_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t39, t42);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                                    if (!t43) {
                                        goto gm_lb10;
                                    }
                                    gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                                    gm_l8 = t44;
                                    void * t45 = gm_l4;
                                    void * t46 = gm_l4;
                                    uint32_t t47 = GM_LD(uint32_t, ((uint8_t *)t46));
                                    uint32_t r48; bool o49 = __builtin_add_overflow(t47, ((uint32_t)1ULL), &r48);
                                    if (o49) gm_trap("integer overflow in `+`", gm_srcbq9k9kvdokbf, 349, 17);
                                    uint32_t t50 = r48;
                                    GM_ST(uint32_t, ((uint8_t *)t45), t50);
                                    void * t51 = gm_l4;
                                    uint32_t t52 = GM_LD(uint32_t, ((uint8_t *)t51));
                                    uint8_t t53 = (t52 > ((uint32_t)40ULL));
                                    if (t53) {
                                        F.ret = ((uint8_t)0);
                                        goto gm_fret;
                                    }
                                    {
                                        void * t54 = gm_l0;
                                        gm_th2lqbo77pvsc t55;
                                        gm_f_pop_vr08sii((void *)&t55, t54);
                                    }
                                    void * t56 = gm_l0;
                                    gm_b16_8 t57 = gm_l8;
                                    gm_b16_8 t58 = gm_l2;
                                    gm_b16_8 t59 = gm_l3;
                                    void * t60 = gm_l4;
                                    uint8_t t61 = gm_f_resolve_within_c8j2tbk_sso7d0d((void *)NULL, cx, NULL, t56, t57, t58, t59, t60);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t62 = (uint8_t)!t61;
                                    if (t62) {
                                        F.ret = ((uint8_t)0);
                                        goto gm_fret;
                                    }
                                    goto gm_lb9;
                                }
gm_lb10:;
                            }
gm_lb9:;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 342, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t63 = gm_l6;
            uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t64;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_rev_parse_3l092b4(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_rev_parse_3l092b4 F;
    gm_b16_8 gm_l0; /* db */
    gm_b16_8 gm_l1; /* rev */
    gm_b16_8 gm_l2; /* spec */
    gm_b0_8 gm_l4; /* <temporary array> */
    gm_b16_8 gm_l5; /* out */
    gm_b16_8 gm_l6; /* t */
    GM_STACK_CHECK(&F, 501u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t3ujhu6qph7de gm_l7;
    uint8_t gm_l8;
    gm_b16_8 t2 = gm_l1;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_anrgoqv((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    {
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sp39731r4i1pk));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(9));
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_svj5vmviieugq));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(8));
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sf9hl2ppv6mim));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(7));
        gm_b16_8 t8 = gm_l2;
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        gm_tdmi4fk9nhqa7 t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 16), t6);
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 32), t7);
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 48), t9);
        F.l3 = t10;
    }
    {
        gm_b16_8 t11 = gm_l0;
        gm_th2lqbo77pvsc t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t12 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t12 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t12), t11);
        ((uint8_t *)&t12)[16] = 1;
        void * t13 = (void *)((uint8_t *)&F.l3);
        uint64_t t14 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(((uint8_t *)t13 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(t14));
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
        void * t17 = (void *)((uint8_t *)&gm_l4);
        uint64_t t18 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(t18));
        gm_f_git_uu8ibkt((void *)&gm_l7, (void *)NULL, cx, NULL, &t12, t16, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t20) {
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
        gm_l5 = t21;
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    gm_b16_8 t22 = gm_l5;
    gm_b16_8 t23 = gm_f_trim_fdrfe6i(t22);
    gm_l6 = t23;
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint8_t t25 = ((t24 == ((uint64_t)40ULL)));
    if (t25) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint8_t t27 = ((t26 == ((uint64_t)64ULL)));
        gm_l8 = t27;
    }
    uint8_t t28 = gm_l8;
    if (t28) {
        gm_b16_8 t29 = gm_l6;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t29);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
inline __attribute__((aligned(4))) void gm_f_rev_parse_3l092b4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_rev_parse_3l092b4 F;
    gm_b16_8 gm_l0; /* db */
    gm_b16_8 gm_l1; /* rev */
    gm_b16_8 gm_l2; /* spec */
    gm_b0_8 gm_l4; /* <temporary array> */
    gm_b16_8 gm_l5; /* out */
    gm_b16_8 gm_l6; /* t */
    GM_STACK_CHECK(&F, 501u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t3ujhu6qph7de gm_l7;
    uint8_t gm_l8;
    gm_b16_8 t2 = gm_l1;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_anrgoqv_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    {
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sp39731r4i1pk));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(9));
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_svj5vmviieugq));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(8));
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sf9hl2ppv6mim));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(7));
        gm_b16_8 t8 = gm_l2;
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        gm_tdmi4fk9nhqa7 t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 16), t6);
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 32), t7);
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 48), t9);
        F.l3 = t10;
    }
    {
        gm_b16_8 t11 = gm_l0;
        gm_th2lqbo77pvsc t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t12 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t12 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t12), t11);
        ((uint8_t *)&t12)[16] = 1;
        void * t13 = (void *)((uint8_t *)&F.l3);
        uint64_t t14 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(((uint8_t *)t13 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(t14));
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
        void * t17 = (void *)((uint8_t *)&gm_l4);
        uint64_t t18 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(t18));
        gm_f_git_uu8ibkt_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, &t12, t16, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t20) {
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
        gm_l5 = t21;
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    gm_b16_8 t22 = gm_l5;
    gm_b16_8 t23 = gm_f_trim_fdrfe6i(t22);
    gm_l6 = t23;
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint8_t t25 = ((t24 == ((uint64_t)40ULL)));
    if (t25) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint8_t t27 = ((t26 == ((uint64_t)64ULL)));
        gm_l8 = t27;
    }
    uint8_t t28 = gm_l8;
    if (t28) {
        gm_b16_8 t29 = gm_l6;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t29);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_sanitize_modes_mvteloh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_sanitize_modes_mvteloh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_scoped_checksum_c8n8p84(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_scoped_checksum_c8n8p84 F;
    gm_b16_8 gm_l0; /* root */
    gm_b16_8 gm_l1; /* dirs */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* d */
    gm_tivanu2mfcv6o gm_l8; /* zero */
    gm_t2doi72kmmlil gm_l9; /* ff */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l13; /* target */
    gm_t2doi72kmmlil gm_l14; /* <temporary array> */
    gm_toe5fmr3vvf4d gm_l15; /* err */
    gm_b16_8 gm_l16; /* data */
    gm_t2doi72kmmlil gm_l17; /* <temporary array> */
    gm_t7mlrlibdq1ja gm_l18; /* d */
    GM_STACK_CHECK(&F, 1585u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l19;
    gm_tl572d7579hns gm_l20;
    gm_tl572d7579hns gm_l21;
    gm_t5uv522f0p612 gm_l22;
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_69se6ht((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t14;
    }
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_b7l80f8((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t15;
    }
    gm_b16_8 t16 = gm_l1;
    gm_l4 = t16;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t17 = gm_l5;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t22 = gm_l5;
                {
                    {
                        gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t20) + (uintptr_t)t22 * 16));
                        gm_l6 = t23;
                        {
                            void * t24 = (void *)((uint8_t *)&F.l3);
                            gm_b16_8 t25 = gm_l6;
                            gm_trqfvmjtt4sij t26;
                            gm_f_path_names_j9i34l1((void *)&t26, (void *)NULL, cx, NULL, t25);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t27 = gm_f_push_vnejmrp((void *)NULL, cx, NULL, t24, &t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t29 = ((t28 == ((uint64_t)0ULL)));
                        if (t29) {
                            gm_b16_8 t30 = gm_l0;
                            gm_l19 = t30;
                        } else {
                            gm_b16_8 t31 = gm_l0;
                            gm_b16_8 t32 = gm_l6;
                            gm_b16_8 t33 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t31, t32);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l19 = t33;
                        }
                        {
                            gm_b16_8 t34 = gm_l19;
                            gm_b16_8 t35 = gm_l6;
                            void * t36 = (void *)((uint8_t *)&F.l2);
                            gm_f_collect_entries_al4dgqv((void *)&gm_l20, (void *)NULL, cx, NULL, t34, t35, t36);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                        if (t37) {
                        } else {
                            gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l20) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t38);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 378, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l5;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t40;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
        gm_f_check_link_chains_sttldqn((void *)&gm_l21, (void *)NULL, cx, NULL, t42, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t45 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
    if (t45) {
    } else {
        gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l21) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t46);
        goto gm_fdone;
    }
    gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_closure t48 = ((gm_closure){GM_PTR_TAG(gm_f_fn_h8p4ukt), NULL, cx});
    gm_f_sort_by_5d2ijcl(t47, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_tq14qvifgdvpm t49;
        gm_f_init_s32ien0((void *)&t49);
        F.l7 = t49;
    }
    gm_tivanu2mfcv6o t50;
    GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)0ULL));
    gm_l8 = t50;
    gm_t2doi72kmmlil t51;
    for (size_t i52 = 0; i52 < 8; i52++) GM_ST(uint8_t, (uint8_t *)&t51 + i52 * 1, ((uint8_t)255ULL));
    gm_l9 = t51;
    gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_l10 = t53;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t54 = gm_l11;
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t56 = (t54 < t55);
            if (!t56) {
                goto gm_lb6;
            }
            {
                void * t57 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t59 = gm_l11;
                {
                    {
                        memmove(((uint8_t *)&F.l12), (((uint8_t *)t57) + (uintptr_t)t59 * 56), 56);
                        void * t60 = (void *)((uint8_t *)&F.l7);
                        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                        gm_f_update_pn3fq6a(t60, t61);
                        void * t62 = (void *)((uint8_t *)&F.l7);
                        void * t63 = (void *)((uint8_t *)&gm_l8);
                        uint64_t t64 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t65;
                        GM_ST(void *, (uint8_t *)&t65, (void *)(((uint8_t *)t63 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(t64));
                        gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                        gm_f_update_pn3fq6a(t62, t66);
                        {
                            {
                                uint8_t t67 = (uint8_t)(((((uint8_t *)&F.l12) + 32))[16] != 0);
                                if (!t67) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)&F.l12) + 32));
                                gm_l13 = t68;
                                void * t69 = (void *)((uint8_t *)&F.l7);
                                void * t70 = (void *)((uint8_t *)&gm_l9);
                                uint64_t t71 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t72;
                                GM_ST(void *, (uint8_t *)&t72, (void *)(((uint8_t *)t70 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(t71));
                                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                                gm_f_update_pn3fq6a(t69, t73);
                                void * t74 = (void *)((uint8_t *)&F.l7);
                                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                gm_t2doi72kmmlil t76 = gm_f_le_bytes_r7p21h4(t75);
                                gm_l14 = t76;
                                void * t77 = (void *)((uint8_t *)&gm_l14);
                                uint64_t t78 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t79;
                                GM_ST(void *, (uint8_t *)&t79, (void *)(((uint8_t *)t77 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(t78));
                                gm_f_update_pn3fq6a(t74, t79);
                                void * t80 = (void *)((uint8_t *)&F.l7);
                                gm_b16_8 t81 = gm_l13;
                                gm_f_update_pn3fq6a(t80, t81);
                                goto gm_lb11;
                            }
gm_lb12:;
                            gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&F.l12) + 16));
                            gm_f_read_all_r9rh9qd((void *)&gm_l22, (void *)NULL, cx, NULL, t82);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t83 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                            if (t83) {
                                gm_b16_8 t84 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l22) + 8));
                                gm_l16 = t84;
                            } else {
                                gm_toe5fmr3vvf4d t85 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l22) + 8));
                                gm_l15 = t85;
                                {
                                    gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)&F.l12) + 16));
                                    gm_toe5fmr3vvf4d t87 = gm_l15;
                                    gm_b16_8 t88 = gm_f_read_message_6p6ba86(t87);
                                    gm_t6j6smj7qoctu t89;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t89 + 0), t86);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t89 + 16), t88);
                                    gm_b16_8 t90 = gm_f_format_04pispc((void *)NULL, cx, NULL, &t89);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t91);
                                    goto gm_fdone;
                                }
                            }
                            void * t92 = (void *)((uint8_t *)&F.l7);
                            uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            gm_t2doi72kmmlil t94 = gm_f_le_bytes_r7p21h4(t93);
                            gm_l17 = t94;
                            void * t95 = (void *)((uint8_t *)&gm_l17);
                            uint64_t t96 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t97;
                            GM_ST(void *, (uint8_t *)&t97, (void *)(((uint8_t *)t95 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(t96));
                            gm_f_update_pn3fq6a(t92, t97);
                            void * t98 = (void *)((uint8_t *)&F.l7);
                            gm_b16_8 t99 = gm_l16;
                            gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
                            gm_f_update_pn3fq6a(t98, t100);
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 387, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t101 = gm_l11;
            uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t102;
        }
    }
gm_lb6:;
    {
        void * t103 = (void *)((uint8_t *)&F.l7);
        gm_t7mlrlibdq1ja t104;
        gm_f_final_rg5ko3p((void *)&t104, t103);
        gm_l18 = t104;
    }
    {
        void * t105 = (void *)((uint8_t *)&gm_l18);
        uint64_t t106 = ((uintptr_t)((uint64_t)32ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t107;
        GM_ST(void *, (uint8_t *)&t107, (void *)(((uint8_t *)t105 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t107 + 8, (uintptr_t)(t106));
        gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
        gm_b16_8 t109 = gm_f_hex_euih242((void *)NULL, cx, NULL, t108);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t110;
        GM_ST(gm_b16_8, ((uint8_t *)&t110 + 0), t109);
        gm_b16_8 t111 = gm_f_format_9di2rrs((void *)NULL, cx, NULL, t110);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&t111));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t112);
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
__attribute__((aligned(4))) void gm_f_scoped_checksum_c8n8p84_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_scoped_checksum_c8n8p84 F;
    gm_b16_8 gm_l0; /* root */
    gm_b16_8 gm_l1; /* dirs */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* d */
    gm_tivanu2mfcv6o gm_l8; /* zero */
    gm_t2doi72kmmlil gm_l9; /* ff */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l13; /* target */
    gm_t2doi72kmmlil gm_l14; /* <temporary array> */
    gm_toe5fmr3vvf4d gm_l15; /* err */
    gm_b16_8 gm_l16; /* data */
    gm_t2doi72kmmlil gm_l17; /* <temporary array> */
    gm_t7mlrlibdq1ja gm_l18; /* d */
    GM_STACK_CHECK(&F, 1585u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l19;
    gm_tl572d7579hns gm_l20;
    gm_tl572d7579hns gm_l21;
    gm_t5uv522f0p612 gm_l22;
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_69se6ht_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t14;
    }
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_b7l80f8_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t15;
    }
    gm_b16_8 t16 = gm_l1;
    gm_l4 = t16;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t17 = gm_l5;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t22 = gm_l5;
                {
                    {
                        gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t20) + (uintptr_t)t22 * 16));
                        gm_l6 = t23;
                        {
                            void * t24 = (void *)((uint8_t *)&F.l3);
                            gm_b16_8 t25 = gm_l6;
                            gm_trqfvmjtt4sij t26;
                            gm_f_path_names_j9i34l1_sso7d0d((void *)&t26, (void *)NULL, cx, NULL, t25);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t27 = gm_f_push_vnejmrp_sso7d0d((void *)NULL, cx, NULL, t24, &t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t29 = ((t28 == ((uint64_t)0ULL)));
                        if (t29) {
                            gm_b16_8 t30 = gm_l0;
                            gm_l19 = t30;
                        } else {
                            gm_b16_8 t31 = gm_l0;
                            gm_b16_8 t32 = gm_l6;
                            gm_b16_8 t33 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t31, t32);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l19 = t33;
                        }
                        {
                            gm_b16_8 t34 = gm_l19;
                            gm_b16_8 t35 = gm_l6;
                            void * t36 = (void *)((uint8_t *)&F.l2);
                            gm_f_collect_entries_al4dgqv_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t34, t35, t36);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                        if (t37) {
                        } else {
                            gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l20) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t38);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 378, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l5;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t40;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
        gm_f_check_link_chains_sttldqn_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t42, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t45 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
    if (t45) {
    } else {
        gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l21) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t46);
        goto gm_fdone;
    }
    gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_closure t48 = ((gm_closure){GM_PTR_TAG(gm_f_fn_h8p4ukt), NULL, cx});
    gm_f_sort_by_5d2ijcl(t47, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_tq14qvifgdvpm t49;
        gm_f_init_s32ien0((void *)&t49);
        F.l7 = t49;
    }
    gm_tivanu2mfcv6o t50;
    GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)0ULL));
    gm_l8 = t50;
    gm_t2doi72kmmlil t51;
    for (size_t i52 = 0; i52 < 8; i52++) GM_ST(uint8_t, (uint8_t *)&t51 + i52 * 1, ((uint8_t)255ULL));
    gm_l9 = t51;
    gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_l10 = t53;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t54 = gm_l11;
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t56 = (t54 < t55);
            if (!t56) {
                goto gm_lb6;
            }
            {
                void * t57 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t59 = gm_l11;
                {
                    {
                        memmove(((uint8_t *)&F.l12), (((uint8_t *)t57) + (uintptr_t)t59 * 56), 56);
                        void * t60 = (void *)((uint8_t *)&F.l7);
                        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                        gm_f_update_pn3fq6a(t60, t61);
                        void * t62 = (void *)((uint8_t *)&F.l7);
                        void * t63 = (void *)((uint8_t *)&gm_l8);
                        uint64_t t64 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t65;
                        GM_ST(void *, (uint8_t *)&t65, (void *)(((uint8_t *)t63 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(t64));
                        gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                        gm_f_update_pn3fq6a(t62, t66);
                        {
                            {
                                uint8_t t67 = (uint8_t)(((((uint8_t *)&F.l12) + 32))[16] != 0);
                                if (!t67) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)&F.l12) + 32));
                                gm_l13 = t68;
                                void * t69 = (void *)((uint8_t *)&F.l7);
                                void * t70 = (void *)((uint8_t *)&gm_l9);
                                uint64_t t71 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t72;
                                GM_ST(void *, (uint8_t *)&t72, (void *)(((uint8_t *)t70 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(t71));
                                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                                gm_f_update_pn3fq6a(t69, t73);
                                void * t74 = (void *)((uint8_t *)&F.l7);
                                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                gm_t2doi72kmmlil t76 = gm_f_le_bytes_r7p21h4(t75);
                                gm_l14 = t76;
                                void * t77 = (void *)((uint8_t *)&gm_l14);
                                uint64_t t78 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t79;
                                GM_ST(void *, (uint8_t *)&t79, (void *)(((uint8_t *)t77 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(t78));
                                gm_f_update_pn3fq6a(t74, t79);
                                void * t80 = (void *)((uint8_t *)&F.l7);
                                gm_b16_8 t81 = gm_l13;
                                gm_f_update_pn3fq6a(t80, t81);
                                goto gm_lb11;
                            }
gm_lb12:;
                            gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&F.l12) + 16));
                            gm_f_read_all_r9rh9qd_sso7d0d((void *)&gm_l22, (void *)NULL, cx, NULL, t82);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t83 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                            if (t83) {
                                gm_b16_8 t84 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l22) + 8));
                                gm_l16 = t84;
                            } else {
                                gm_toe5fmr3vvf4d t85 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l22) + 8));
                                gm_l15 = t85;
                                {
                                    gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)&F.l12) + 16));
                                    gm_toe5fmr3vvf4d t87 = gm_l15;
                                    gm_b16_8 t88 = gm_f_read_message_6p6ba86(t87);
                                    gm_t6j6smj7qoctu t89;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t89 + 0), t86);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t89 + 16), t88);
                                    gm_b16_8 t90 = gm_f_format_04pispc_sso7d0d((void *)NULL, cx, NULL, &t89);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t91);
                                    goto gm_fdone;
                                }
                            }
                            void * t92 = (void *)((uint8_t *)&F.l7);
                            uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            gm_t2doi72kmmlil t94 = gm_f_le_bytes_r7p21h4(t93);
                            gm_l17 = t94;
                            void * t95 = (void *)((uint8_t *)&gm_l17);
                            uint64_t t96 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t97;
                            GM_ST(void *, (uint8_t *)&t97, (void *)(((uint8_t *)t95 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(t96));
                            gm_f_update_pn3fq6a(t92, t97);
                            void * t98 = (void *)((uint8_t *)&F.l7);
                            gm_b16_8 t99 = gm_l16;
                            gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
                            gm_f_update_pn3fq6a(t98, t100);
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 387, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t101 = gm_l11;
            uint64_t t102 = (uint64_t)((uint64_t)t101 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t102;
        }
    }
gm_lb6:;
    {
        void * t103 = (void *)((uint8_t *)&F.l7);
        gm_t7mlrlibdq1ja t104;
        gm_f_final_rg5ko3p((void *)&t104, t103);
        gm_l18 = t104;
    }
    {
        void * t105 = (void *)((uint8_t *)&gm_l18);
        uint64_t t106 = ((uintptr_t)((uint64_t)32ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t107;
        GM_ST(void *, (uint8_t *)&t107, (void *)(((uint8_t *)t105 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t107 + 8, (uintptr_t)(t106));
        gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
        gm_b16_8 t109 = gm_f_hex_euih242_sso7d0d((void *)NULL, cx, NULL, t108);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t110;
        GM_ST(gm_b16_8, ((uint8_t *)&t110 + 0), t109);
        gm_b16_8 t111 = gm_f_format_9di2rrs_sso7d0d((void *)NULL, cx, NULL, t110);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&t111));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t112);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_stamp_of_li2ggn0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_stamp_of_li2ggn0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_store_for_package_347124r(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_store_for_package_347124r F;
    gm_b16_8 gm_l0; /* root */
    gm_b16_8 gm_l1; /* d */
    GM_STACK_CHECK(&F, 265u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l2;
    {
        {
            gm_f_cache_dir_81h90qu((void *)&gm_l2, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
            gm_l1 = t5;
            gm_b16_8 t6 = gm_l1;
            gm_b16_8 t7;
            GM_ST(void *, (uint8_t *)&t7, (void *)(gm_s0k6ioi39f878));
            GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(3));
            gm_b16_8 t8 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t6, t7);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t9;
            GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t8);
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t10 = gm_l0;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_s2df2fvelno2h));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(6));
    gm_b16_8 t12 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_st3m5iduoqh8b));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(4));
    gm_b16_8 t14 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t15;
    GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
    F.ret = t15;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_store_for_package_347124r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_store_for_package_347124r F;
    gm_b16_8 gm_l0; /* root */
    gm_b16_8 gm_l1; /* d */
    GM_STACK_CHECK(&F, 265u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l2;
    {
        {
            gm_f_cache_dir_81h90qu_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
            gm_l1 = t5;
            gm_b16_8 t6 = gm_l1;
            gm_b16_8 t7;
            GM_ST(void *, (uint8_t *)&t7, (void *)(gm_s0k6ioi39f878));
            GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(3));
            gm_b16_8 t8 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t6, t7);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t9;
            GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t8);
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t10 = gm_l0;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_s2df2fvelno2h));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(6));
    gm_b16_8 t12 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_st3m5iduoqh8b));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(4));
    gm_b16_8 t14 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t15;
    GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
    F.ret = t15;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_tree_checksum_k6o2imm(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) void gm_f_tree_checksum_k6o2imm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_walk_modes_a6t3e94(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_walk_modes_a6t3e94_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_closure a1);
