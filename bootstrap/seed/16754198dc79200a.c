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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kltovid0hhm_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ko9lbnen6i8_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; } gm_thpdbp3q7rdrc;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; } gm_t0am46iohlpol;
typedef struct { uint64_t f0; gm_thpdbp3q7rdrc f1; } gm_t1uu63rb5qtc2;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; } gm_t724v60om7sh5;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_thpdbp3q7rdrc) == 16 && _Alignof(gm_thpdbp3q7rdrc) == 4 && offsetof(gm_thpdbp3q7rdrc, f0) == 0 && offsetof(gm_thpdbp3q7rdrc, f1) == 4 && offsetof(gm_thpdbp3q7rdrc, f2) == 8 && offsetof(gm_thpdbp3q7rdrc, f3) == 12, "layout of `(u32, u32, u32, u32)`");
typedef struct { gm_thpdbp3q7rdrc f0; uint8_t f1; uint8_t pe[3]; } gm_trphdlptjo4b3;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; uint8_t f4; uint8_t p5[3]; uint32_t f5; uint32_t f6; uint32_t f7; uint32_t f8; uint32_t f9; uint8_t p10[4]; int64_t f10; } gm_tv02ib90236ti;
_Static_assert(sizeof(gm_t0am46iohlpol) == 2 && _Alignof(gm_t0am46iohlpol) == 1 && offsetof(gm_t0am46iohlpol, f0) == 0 && offsetof(gm_t0am46iohlpol, f1) == 1, "layout of `(Command, Command)`");
_Static_assert(sizeof(gm_t1uu63rb5qtc2) == 24 && _Alignof(gm_t1uu63rb5qtc2) == 8 && offsetof(gm_t1uu63rb5qtc2, f0) == 0 && offsetof(gm_t1uu63rb5qtc2, f1) == 8, "layout of `(usize, Tail)`");
_Static_assert(sizeof(gm_t724v60om7sh5) == 5 && _Alignof(gm_t724v60om7sh5) == 1 && offsetof(gm_t724v60om7sh5, f0) == 0 && offsetof(gm_t724v60om7sh5, f1) == 1 && offsetof(gm_t724v60om7sh5, f2) == 2 && offsetof(gm_t724v60om7sh5, f3) == 3 && offsetof(gm_t724v60om7sh5, f4) == 4, "layout of `(Keyword, Keyword, Keyword, Keyword, Keyword)`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_trphdlptjo4b3) == 20 && _Alignof(gm_trphdlptjo4b3) == 4 && offsetof(gm_trphdlptjo4b3, f0) == 0 && offsetof(gm_trphdlptjo4b3, f1) == 16, "layout of `?Tail`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tv02ib90236ti) == 40 && _Alignof(gm_tv02ib90236ti) == 8 && offsetof(gm_tv02ib90236ti, f0) == 0 && offsetof(gm_tv02ib90236ti, f1) == 1 && offsetof(gm_tv02ib90236ti, f2) == 2 && offsetof(gm_tv02ib90236ti, f3) == 3 && offsetof(gm_tv02ib90236ti, f4) == 4 && offsetof(gm_tv02ib90236ti, f5) == 8 && offsetof(gm_tv02ib90236ti, f6) == 12 && offsetof(gm_tv02ib90236ti, f7) == 16 && offsetof(gm_tv02ib90236ti, f8) == 20 && offsetof(gm_tv02ib90236ti, f9) == 24 && offsetof(gm_tv02ib90236ti, f10) == 32, "layout of `Ins`");
struct gm_fr_args_of_c1jph0l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_empty_slice_3hv2fvk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_j41rrvu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_7hs67uj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_rhp5cfk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_has_args_f3uehb5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_pvg93sg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_loop_tail_calls_vtgmj1v {
    gm_frame h;
    gm_b16_8 l16; /* uses */
    gm_trqfvmjtt4sij l23; /* tails */
    gm_trqfvmjtt4sij l34; /* params */
    gm_trqfvmjtt4sij l35; /* rest */
    gm_b16_8 l40; /* news */
    gm_trqfvmjtt4sij l41; /* phis */
    gm_tv02ib90236ti l45; /* i */
    gm_tv02ib90236ti l78; /* i */
    uint8_t ret;
};
struct gm_fr_neutral_ukilf7c {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_new_ins_0iqo16j {
    gm_frame h;
    gm_tv02ib90236ti l1; /* i */
    uint32_t ret;
};
struct gm_fr_now_3avmp4t {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_pop_570g79n {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_push_7g6eqp6 {
    gm_frame h;
    gm_tv02ib90236ti l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_peh94vo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_80s6ctu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_gnc83ms {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tail_of_laf379o {
    gm_frame h;
    gm_trphdlptjo4b3 ret;
};
inline bool gm_eqskds3peaki(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_args_of_c1jph0l(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3hv2fvk(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_rhp5cfk(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) void gm_f_for_each_operand_or5iqkt(void * a0, void * a1, gm_closure a2);
inline __attribute__((aligned(4))) uint8_t gm_f_has_args_f3uehb5(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_41b084m(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_insert_d2f3mei(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_insert_d2f3mei_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_insert_d2f3mei_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2);
__attribute__((aligned(4))) uint8_t gm_f_is_pure_ik3hok8(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pvg93sg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pvg93sg_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pvg93sg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_loop_tail_calls_vtgmj1v(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_loop_tail_calls_vtgmj1v_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_loop_tail_calls_vtgmj1v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_bqbf5rp_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint32_t a1, const void * a2);
inline __attribute__((aligned(4))) int64_t gm_f_neutral_ukilf7c(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint32_t gm_f_new_block_9e7d5je_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_now_3avmp4t(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_phi_type_vjj049l(void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_peh94vo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_peh94vo_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_peh94vo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gnc83ms(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gnc83ms_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gnc83ms_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) void gm_f_tail_of_laf379o(void *gm_out, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_trphdlptjo4b3 gm_f_tail_of_laf379o_c(void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_terminator_vfgmu2g(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_update_preds_3o2akde(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_update_preds_3o2akde_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_update_preds_3o2akde_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
extern const uint8_t gm_cdeitfka372[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5[1] __attribute__((aligned(1)));
extern const uint8_t gm_cg5k7kifjv5_2[1] __attribute__((aligned(1)));
extern const gm_kltovid0hhm_t gm_kltovid0hhm[1] __attribute__((aligned(8)));
extern const gm_ko9lbnen6i8_t gm_ko9lbnen6i8[1] __attribute__((aligned(8)));
extern const char gm_srcdfduguk3l2aa[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srco6vk2t1k7lkg[];
extern const char gm_srcrgc9bkquf6nr[];
inline bool gm_eqskds3peaki(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_args_of_c1jph0l(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_args_of_c1jph0l F;
    void * gm_l0; /* f */
    void * gm_l1; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 48));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 48) + 8));
    void * t5 = gm_l1;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t5) + 20));
    void * t7 = gm_l1;
    uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)t7) + 20));
    void * t9 = gm_l1;
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)t9) + 24));
    uint32_t r11; bool o12 = __builtin_add_overflow(t8, t10, &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srco6vk2t1k7lkg, 350, 68);
    uint32_t t13 = r11;
    uint64_t t14 = (uintptr_t)t6;
    uint64_t t15 = (uintptr_t)t13;
    if (t14 > t15 || t15 > (uintptr_t)t4) gm_trap_slice(t14, t15, t4, gm_srco6vk2t1k7lkg, 350, 56);
    uint64_t t16 = ((uintptr_t)t13) - (uintptr_t)t6;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(((uint8_t *)t3 + (uintptr_t)t6 * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(t16));
    F.ret = t17;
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
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3hv2fvk(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3hv2fvk F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_j41rrvu F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t16 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_rhp5cfk(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_fn_rhp5cfk F;
    uint32_t gm_l0; /* x */
    void * gm_l1; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_loop_tail_calls_vtgmj1v *)((&F.h)->up))->l16));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_loop_tail_calls_vtgmj1v *)((&F.h)->up))->l16) + 8));
    uint32_t t4 = gm_l0;
    if ((uintptr_t)t4 >= (uintptr_t)(t3)) gm_trap_index((uintptr_t)t4, t3, gm_srcdfduguk3l2aa, 30, 95);
    void * t5 = (void *)(((uint8_t *)t2) + (uintptr_t)t4 * 4);
    gm_l1 = t5;
    void * t6 = gm_l1;
    void * t7 = gm_l1;
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)t7));
    uint32_t r9; bool o10 = __builtin_add_overflow(t8, ((uint32_t)1ULL), &r9);
    if (o10) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 30, 95);
    uint32_t t11 = r9;
    GM_ST(uint32_t, ((uint8_t *)t6), t11);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_has_args_f3uehb5(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_args_f3uehb5 F;
    gm_t9qkh0rsooc8d gm_l0; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 10u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)7ULL));
    gm_t9qkh0rsooc8d t4;
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)65ULL));
    gm_t0am46iohlpol t5;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t5 + 0), t3);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t5 + 1), t4);
    uint8_t t6 = 0;
    if (gm_eqskds3peaki(((uint8_t *)&t5) + 0, ((uint8_t *)&t2))) t6 = 1;
    if (gm_eqskds3peaki(((uint8_t *)&t5) + 1, ((uint8_t *)&t2))) t6 = 1;
    uint8_t t7 = (uint8_t)(t6);
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_pvg93sg(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_pvg93sg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3hv2fvk();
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
inline __attribute__((aligned(4))) void gm_f_list_pvg93sg_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_pvg93sg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3hv2fvk();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_pvg93sg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_pvg93sg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3hv2fvk();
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
inline __attribute__((aligned(4))) int64_t gm_f_neutral_ukilf7c(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_neutral_ukilf7c F;
    gm_t9qkh0rsooc8d gm_l0; /* op */
    GM_STACK_CHECK_SHALLOW(&F, 37u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t gm_l1;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)11ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_l1 = ((int64_t)1LL);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)12ULL));
            if (!t9) {
                goto gm_lb3;
            }
            gm_l1 = ((int64_t)-1LL);
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l1 = ((int64_t)0LL);
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 137, 33);
    }
gm_lb1:;
    int64_t t10 = gm_l1;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 346, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 346, 5);
    uint32_t t11 = (uint32_t)t10;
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6_s8bq5vr((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 346, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 346, 5);
    uint32_t t11 = (uint32_t)t10;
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
inline __attribute__((aligned(4))) uint32_t gm_f_new_ins_0iqo16j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_new_ins_0iqo16j F;
    void * gm_l0; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_b0_1 t4 = gm_f_push_7g6eqp6_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tv02ib90236ti *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srco6vk2t1k7lkg, 346, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco6vk2t1k7lkg, 346, 5);
    uint32_t t11 = (uint32_t)t10;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_570g79n F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    uint32_t gm_l2; /* x */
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
        gm_t9805qtonbsag t6;
        memset(&t6, 0, sizeof t6);
        F.ret = t6;
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint64_t t10 = gm_l1;
    uint64_t x13 = t10;
    uint64_t r11 = (uint64_t)(x13 - ((uint64_t)1ULL)); bool o12 = r11 > x13;
    if (o12) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
    uint64_t t14 = r11;
    if ((uintptr_t)t14 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t14, t9, gm_srcrgc9bkquf6nr, 148, 10);
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t8) + (uintptr_t)t14 * 4));
    gm_l2 = t15;
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t17) + 8));
    uint64_t t20 = gm_l1;
    uint64_t x23 = t20;
    uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
    if (o22) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t24 = r21;
    uint64_t t25 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t26 = (uintptr_t)t24;
    if (t25 > t26 || t26 > (uintptr_t)t19) gm_trap_slice(t25, t26, t19, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t27 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t28);
    uint32_t t29 = gm_l2;
    gm_t9805qtonbsag t30;
    GM_ST(uint8_t, (uint8_t *)&t30 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t30 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t30), t29);
    ((uint8_t *)&t30)[4] = 1;
    F.ret = t30;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_j41rrvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_80s6ctu_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_peh94vo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1) {
    struct gm_fr_push_peh94vo F;
    void * gm_l0; /* l */
    gm_thpdbp3q7rdrc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3hv2fvk();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_gnc83ms((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_thpdbp3q7rdrc t15 = gm_l1;
    GM_ST(gm_thpdbp3q7rdrc, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_peh94vo_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1) {
    struct gm_fr_push_peh94vo F;
    void * gm_l0; /* l */
    gm_thpdbp3q7rdrc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3hv2fvk();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_gnc83ms_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_thpdbp3q7rdrc t15 = gm_l1;
    GM_ST(gm_thpdbp3q7rdrc, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_peh94vo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_thpdbp3q7rdrc a1) {
    struct gm_fr_push_peh94vo F;
    void * gm_l0; /* l */
    gm_thpdbp3q7rdrc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3hv2fvk();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_gnc83ms_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_thpdbp3q7rdrc t15 = gm_l1;
    GM_ST(gm_thpdbp3q7rdrc, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_80s6ctu F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gnc83ms(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_gnc83ms F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gnc83ms_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_gnc83ms F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gnc83ms_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_gnc83ms F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)4ULL));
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_rhp5cfk(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) uint8_t gm_f_loop_tail_calls_vtgmj1v(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_loop_tail_calls_vtgmj1v F;
    void * gm_l0; /* f */
    uint8_t gm_l1; /* calls */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* b */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* v */
    void * gm_l8; /* i */
    uint32_t gm_l9; /* start */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint32_t gm_l12; /* b */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint32_t gm_l15; /* v */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* b */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint32_t gm_l22; /* v */
    uint32_t gm_l24; /* sum */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint32_t gm_l27; /* b */
    gm_thpdbp3q7rdrc gm_l28; /* t */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint32_t gm_l31; /* b */
    void * gm_l32; /* r */
    uint32_t gm_l33; /* head */
    gm_b16_8 gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint32_t gm_l38; /* v */
    uint32_t gm_l39; /* n */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint32_t gm_l44; /* v */
    uint32_t gm_l46; /* at */
    gm_b16_8 gm_l47; /* <tmp> */
    uint64_t gm_l48; /* <tmp> */
    gm_thpdbp3q7rdrc gm_l49; /* t */
    uint32_t gm_l50; /* p */
    uint32_t gm_l51; /* first */
    uint32_t gm_l52; /* so_far */
    uint32_t gm_l53; /* at */
    gm_b16_8 gm_l54; /* <tmp> */
    uint64_t gm_l55; /* <tmp> */
    gm_b16_8 gm_l56; /* <tmp> */
    uint64_t gm_l57; /* <tmp> */
    uint32_t gm_l58; /* b */
    uint64_t gm_l59; /* <tmp> */
    uint64_t gm_l60; /* <tmp> */
    uint64_t gm_l61; /* k */
    gm_b16_8 gm_l62; /* <tmp> */
    uint64_t gm_l63; /* <tmp> */
    gm_thpdbp3q7rdrc gm_l64; /* t */
    gm_b16_8 gm_l65; /* <tmp> */
    uint64_t gm_l66; /* <tmp> */
    uint32_t gm_l67; /* b */
    void * gm_l68; /* r */
    uint32_t gm_l69; /* v */
    uint32_t gm_l70; /* jump */
    uint32_t gm_l71; /* all */
    gm_b16_8 gm_l72; /* <tmp> */
    uint64_t gm_l73; /* <tmp> */
    uint64_t gm_l74; /* k */
    gm_thpdbp3q7rdrc gm_l75; /* t */
    void * gm_l76; /* xs */
    uint32_t gm_l77; /* next */
    gm_closure gm_l79; /* now */
    gm_b16_8 gm_l80; /* <tmp> */
    uint64_t gm_l81; /* <tmp> */
    uint32_t gm_l82; /* b */
    gm_b16_8 gm_l83; /* <tmp> */
    uint64_t gm_l84; /* <tmp> */
    uint32_t gm_l85; /* v */
    void * gm_l86; /* i */
    uint32_t gm_l87; /* <tmp> */
    uint32_t gm_l88; /* <tmp> */
    uint32_t gm_l89; /* k */
    GM_STACK_CHECK(&F, 5618u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l90;
    uint8_t gm_l91;
    gm_trphdlptjo4b3 gm_l92;
    uint8_t gm_l93;
    uint8_t gm_l94;
    gm_t9805qtonbsag gm_l95;
    gm_t1uu63rb5qtc2 gm_l96;
    int64_t gm_l97;
    {
        gm_l1 = ((uint8_t)0);
        void * t110 = gm_l0;
        gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)t110) + 128));
        gm_l2 = t111;
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t113 = gm_l3;
                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t115 = (t113 < t114);
                if (!t115) {
                    goto gm_lb1;
                }
                {
                    void * t116 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t118 = gm_l3;
                    {
                        {
                            uint32_t t119 = GM_LD(uint32_t, (((uint8_t *)t116) + (uintptr_t)t118 * 4));
                            gm_l4 = t119;
                            void * t120 = gm_l0;
                            void * t121 = GM_LD(void *, (((uint8_t *)t120) + 88));
                            uint64_t t122 = GM_LD(uint64_t, ((((uint8_t *)t120) + 88) + 8));
                            uint32_t t123 = gm_l4;
                            if ((uintptr_t)t123 >= (uintptr_t)(t122)) gm_trap_index((uintptr_t)t123, t122, gm_srcdfduguk3l2aa, 18, 18);
                            gm_b16_8 t124 = GM_LD(gm_b16_8, (((uint8_t *)t121) + (uintptr_t)t123 * 88));
                            gm_l5 = t124;
                            gm_l6 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t126 = gm_l6;
                                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint8_t t128 = (t126 < t127);
                                    if (!t128) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t129 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                        uint64_t t131 = gm_l6;
                                        {
                                            {
                                                uint32_t t132 = GM_LD(uint32_t, (((uint8_t *)t129) + (uintptr_t)t131 * 4));
                                                gm_l7 = t132;
                                                void * t133 = gm_l0;
                                                void * t134 = GM_LD(void *, (((uint8_t *)t133) + 8));
                                                uint64_t t135 = GM_LD(uint64_t, ((((uint8_t *)t133) + 8) + 8));
                                                uint32_t t136 = gm_l7;
                                                if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_srcdfduguk3l2aa, 19, 19);
                                                void * t137 = (void *)(((uint8_t *)t134) + (uintptr_t)t136 * 40);
                                                gm_l8 = t137;
                                                {
                                                    {
                                                        void * t138 = gm_l8;
                                                        gm_t9qkh0rsooc8d t139 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t138));
                                                        uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&t139) + 0));
                                                        uint8_t t141 = (uint8_t)((t140 == ((uint8_t)65ULL)));
                                                        if (!t141) {
                                                            goto gm_lb12;
                                                        }
                                                        void * t142 = gm_l8;
                                                        uint32_t t143 = GM_LD(uint32_t, (((uint8_t *)t142) + 8));
                                                        uint8_t t144 = ((t143 == ((uint32_t)4294967295ULL)));
                                                        if (!t144) {
                                                            goto gm_lb12;
                                                        }
                                                        void * t145 = gm_l8;
                                                        int64_t t146 = GM_LD(int64_t, (((uint8_t *)t145) + 32));
                                                        void * t147 = gm_l0;
                                                        uint32_t t148 = GM_LD(uint32_t, ((uint8_t *)t147));
                                                        int64_t t149 = (int64_t)t148;
                                                        uint8_t t150 = ((t146 == t149));
                                                        if (!t150) {
                                                            goto gm_lb12;
                                                        }
                                                        gm_t9qkh0rsooc8d t151;
                                                        GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)65ULL));
                                                        gm_l1 = ((uint8_t)1);
                                                        goto gm_lb11;
                                                    }
gm_lb12:;
                                                }
gm_lb11:;
                                                void * t152 = gm_l8;
                                                gm_t9qkh0rsooc8d t153 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t152));
                                                uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&t153) + 0));
                                                uint8_t t155 = (uint8_t)((t154 == ((uint8_t)3ULL)));
                                                gm_t9qkh0rsooc8d t156;
                                                GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)3ULL));
                                                if (t155) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 18, 9);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t157 = gm_l6;
                                    uint64_t t158 = (uint64_t)((uint64_t)t157 + (uint64_t)((uint64_t)1ULL));
                                    gm_l6 = t158;
                                }
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 17, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t159 = gm_l3;
                uint64_t t160 = (uint64_t)((uint64_t)t159 + (uint64_t)((uint64_t)1ULL));
                gm_l3 = t160;
            }
        }
gm_lb1:;
    }
    {
        uint8_t t161 = gm_l1;
        uint8_t t162 = (uint8_t)!t161;
        if (t162) {
            gm_l91 = ((uint8_t)1);
        } else {
            void * t163 = gm_l0;
            uint64_t t164 = GM_LD(uint64_t, ((((uint8_t *)t163) + 288) + 8));
            uint8_t t165 = (t164 > ((uint64_t)0ULL));
            gm_l91 = t165;
        }
        uint8_t t166 = gm_l91;
        if (t166) {
            gm_l90 = ((uint8_t)1);
        } else {
            void * t167 = gm_l0;
            uint32_t t168 = GM_LD(uint32_t, (((uint8_t *)t167) + 408));
            uint8_t t169 = (!(t168 == ((uint32_t)4294967295ULL)));
            gm_l90 = t169;
        }
        uint8_t t170 = gm_l90;
        if (t170) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t171 = gm_l0;
        void * t172 = GM_LD(void *, (((uint8_t *)t171) + 128));
        uint64_t t173 = GM_LD(uint64_t, ((((uint8_t *)t171) + 128) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t173)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t173, gm_srcdfduguk3l2aa, 26, 14);
        uint32_t t174 = GM_LD(uint32_t, (((uint8_t *)t172) + (uintptr_t)((uint64_t)0ULL) * 4));
        gm_l9 = t174;
        void * t175 = gm_l0;
        void * t176 = GM_LD(void *, (((uint8_t *)t175) + 88));
        uint64_t t177 = GM_LD(uint64_t, ((((uint8_t *)t175) + 88) + 8));
        uint32_t t178 = gm_l9;
        if ((uintptr_t)t178 >= (uintptr_t)(t177)) gm_trap_index((uintptr_t)t178, t177, gm_srcdfduguk3l2aa, 27, 8);
        uint64_t t179 = GM_LD(uint64_t, (((((uint8_t *)t176) + (uintptr_t)t178 * 88) + 40) + 8));
        uint8_t t180 = (t179 > ((uint64_t)0ULL));
        if (t180) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t181 = gm_l0;
        gm_b16_8 t182 = GM_LD(gm_b16_8, (((uint8_t *)t181) + 128));
        gm_l10 = t182;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t184 = gm_l11;
                uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t186 = (t184 < t185);
                if (!t186) {
                    goto gm_lb13;
                }
                {
                    void * t187 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t189 = gm_l11;
                    {
                        {
                            uint32_t t190 = GM_LD(uint32_t, (((uint8_t *)t187) + (uintptr_t)t189 * 4));
                            gm_l12 = t190;
                            uint32_t t191 = gm_l12;
                            uint32_t t192 = gm_l9;
                            uint8_t t193 = (!(t191 == t192));
                            if (t193) {
                                void * t194 = gm_l0;
                                void * t195 = GM_LD(void *, (((uint8_t *)t194) + 88));
                                uint64_t t196 = GM_LD(uint64_t, ((((uint8_t *)t194) + 88) + 8));
                                uint32_t t197 = gm_l12;
                                if ((uintptr_t)t197 >= (uintptr_t)(t196)) gm_trap_index((uintptr_t)t197, t196, gm_srcdfduguk3l2aa, 28, 53);
                                gm_b16_8 t198 = GM_LD(gm_b16_8, (((uint8_t *)t195) + (uintptr_t)t197 * 88));
                                gm_l13 = t198;
                                gm_l14 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t200 = gm_l14;
                                        uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                        uint8_t t202 = (t200 < t201);
                                        if (!t202) {
                                            goto gm_lb18;
                                        }
                                        {
                                            void * t203 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                            uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                            uint64_t t205 = gm_l14;
                                            {
                                                {
                                                    uint32_t t206 = GM_LD(uint32_t, (((uint8_t *)t203) + (uintptr_t)t205 * 4));
                                                    gm_l15 = t206;
                                                    void * t207 = gm_l0;
                                                    void * t208 = GM_LD(void *, (((uint8_t *)t207) + 8));
                                                    uint64_t t209 = GM_LD(uint64_t, ((((uint8_t *)t207) + 8) + 8));
                                                    uint32_t t210 = gm_l15;
                                                    if ((uintptr_t)t210 >= (uintptr_t)(t209)) gm_trap_index((uintptr_t)t210, t209, gm_srcdfduguk3l2aa, 28, 74);
                                                    gm_t9qkh0rsooc8d t211 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t208) + (uintptr_t)t210 * 40));
                                                    uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&t211) + 0));
                                                    uint8_t t213 = (uint8_t)((t212 == ((uint8_t)6ULL)));
                                                    gm_t9qkh0rsooc8d t214;
                                                    GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)6ULL));
                                                    if (t213) {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    goto gm_lb21;
                                                }
gm_lb22:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 28, 44);
                                            }
gm_lb21:;
                                        }
gm_lb20:;
                                        uint64_t t215 = gm_l14;
                                        uint64_t t216 = (uint64_t)((uint64_t)t215 + (uint64_t)((uint64_t)1ULL));
                                        gm_l14 = t216;
                                    }
                                }
gm_lb18:;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 28, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t217 = gm_l11;
                uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t218;
            }
        }
gm_lb13:;
    }
    {
        void * t219 = gm_l0;
        uint64_t t220 = GM_LD(uint64_t, ((((uint8_t *)t219) + 8) + 8));
        gm_b16_8 t221 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t220, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kltovid0hhm)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t221;
        void * t222 = gm_l0;
        gm_b16_8 t223 = GM_LD(gm_b16_8, (((uint8_t *)t222) + 128));
        gm_l17 = t223;
        gm_l18 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t225 = gm_l18;
                uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint8_t t227 = (t225 < t226);
                if (!t227) {
                    goto gm_lb23;
                }
                {
                    void * t228 = GM_LD(void *, ((uint8_t *)&gm_l17));
                    uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint64_t t230 = gm_l18;
                    {
                        {
                            uint32_t t231 = GM_LD(uint32_t, (((uint8_t *)t228) + (uintptr_t)t230 * 4));
                            gm_l19 = t231;
                            void * t232 = gm_l0;
                            void * t233 = GM_LD(void *, (((uint8_t *)t232) + 88));
                            uint64_t t234 = GM_LD(uint64_t, ((((uint8_t *)t232) + 88) + 8));
                            uint32_t t235 = gm_l19;
                            if ((uintptr_t)t235 >= (uintptr_t)(t234)) gm_trap_index((uintptr_t)t235, t234, gm_srcdfduguk3l2aa, 30, 33);
                            gm_b16_8 t236 = GM_LD(gm_b16_8, (((uint8_t *)t233) + (uintptr_t)t235 * 88));
                            gm_l20 = t236;
                            gm_l21 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t238 = gm_l21;
                                    uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                    uint8_t t240 = (t238 < t239);
                                    if (!t240) {
                                        goto gm_lb28;
                                    }
                                    {
                                        void * t241 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                        uint64_t t242 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                        uint64_t t243 = gm_l21;
                                        {
                                            {
                                                uint32_t t244 = GM_LD(uint32_t, (((uint8_t *)t241) + (uintptr_t)t243 * 4));
                                                gm_l22 = t244;
                                                void * t245 = gm_l0;
                                                void * t246 = gm_l0;
                                                void * t247 = GM_LD(void *, (((uint8_t *)t246) + 8));
                                                uint64_t t248 = GM_LD(uint64_t, ((((uint8_t *)t246) + 8) + 8));
                                                uint32_t t249 = gm_l22;
                                                if ((uintptr_t)t249 >= (uintptr_t)(t248)) gm_trap_index((uintptr_t)t249, t248, gm_srcdfduguk3l2aa, 30, 72);
                                                void * t250 = (void *)(((uint8_t *)t247) + (uintptr_t)t249 * 40);
                                                gm_closure t251 = ((gm_closure){(void *)gm_f_fn_rhp5cfk, (void *)&F.h, cx});
                                                gm_f_for_each_operand_or5iqkt(t245, t250, t251);
                                                if (gm_unw.kind) {
                                                    goto gm_ll237;
                                                }
                                                goto gm_lb31;
                                            }
gm_lb32:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 30, 24);
                                        }
gm_lb31:;
                                    }
gm_lb30:;
                                    uint64_t t252 = gm_l21;
                                    uint64_t t253 = (uint64_t)((uint64_t)t252 + (uint64_t)((uint64_t)1ULL));
                                    gm_l21 = t253;
                                }
                            }
                            goto gm_ls254;
gm_ll237:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb28; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb30; }
                            }
                            goto gm_ll224;
gm_ls254:;
gm_lb28:;
                            goto gm_lb26;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 30, 5);
                    }
gm_lb26:;
                }
gm_lb25:;
                uint64_t t255 = gm_l18;
                uint64_t t256 = (uint64_t)((uint64_t)t255 + (uint64_t)((uint64_t)1ULL));
                gm_l18 = t256;
            }
        }
        goto gm_ls257;
gm_ll224:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb23; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb25; }
        }
        goto gm_lad;
gm_ls257:;
gm_lb23:;
    }
    {
        gm_trqfvmjtt4sij t258;
        gm_f_list_pvg93sg((void *)&t258, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l23 = t258;
        gm_l24 = ((uint32_t)4294967295ULL);
        void * t259 = gm_l0;
        gm_b16_8 t260 = GM_LD(gm_b16_8, (((uint8_t *)t259) + 128));
        gm_l25 = t260;
        gm_l26 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t262 = gm_l26;
                uint64_t t263 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                uint8_t t264 = (t262 < t263);
                if (!t264) {
                    goto gm_lb33;
                }
                {
                    void * t265 = GM_LD(void *, ((uint8_t *)&gm_l25));
                    uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    uint64_t t267 = gm_l26;
                    {
                        {
                            uint32_t t268 = GM_LD(uint32_t, (((uint8_t *)t265) + (uintptr_t)t267 * 4));
                            gm_l27 = t268;
                            void * t269 = gm_l0;
                            uint32_t t270 = gm_l27;
                            gm_b16_8 t271 = F.l16;
                            gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&t271));
                            gm_f_tail_of_laf379o((void *)&gm_l92, t269, t270, t272);
                            uint8_t t273 = (uint8_t)((((uint8_t *)&gm_l92))[16] != 0);
                            if (t273) {
                                gm_thpdbp3q7rdrc t274 = GM_LD(gm_thpdbp3q7rdrc, ((uint8_t *)&gm_l92));
                                gm_l28 = t274;
                            } else {
                                goto gm_lb35;
                            }
                            uint32_t t275 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                            uint8_t t276 = (!(t275 == ((uint32_t)4294967295ULL)));
                            if (t276) {
                                {
                                    {
                                        uint32_t t277 = gm_l24;
                                        uint8_t t278 = (!(t277 == ((uint32_t)4294967295ULL)));
                                        if (!t278) {
                                            goto gm_lb39;
                                        }
                                        void * t279 = gm_l0;
                                        void * t280 = GM_LD(void *, (((uint8_t *)t279) + 8));
                                        uint64_t t281 = GM_LD(uint64_t, ((((uint8_t *)t279) + 8) + 8));
                                        uint32_t t282 = gm_l24;
                                        if ((uintptr_t)t282 >= (uintptr_t)(t281)) gm_trap_index((uintptr_t)t282, t281, gm_srcdfduguk3l2aa, 36, 36);
                                        gm_t9qkh0rsooc8d t283 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t280) + (uintptr_t)t282 * 40));
                                        void * t284 = gm_l0;
                                        void * t285 = GM_LD(void *, (((uint8_t *)t284) + 8));
                                        uint64_t t286 = GM_LD(uint64_t, ((((uint8_t *)t284) + 8) + 8));
                                        uint32_t t287 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                                        if ((uintptr_t)t287 >= (uintptr_t)(t286)) gm_trap_index((uintptr_t)t287, t286, gm_srcdfduguk3l2aa, 36, 57);
                                        gm_t9qkh0rsooc8d t288 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t285) + (uintptr_t)t287 * 40));
                                        uint8_t t289 = (!gm_eqskds3peaki(((uint8_t *)&t283), ((uint8_t *)&t288)));
                                        if (!t289) {
                                            goto gm_lb39;
                                        }
                                        goto gm_lb35;
                                    }
gm_lb39:;
                                }
gm_lb38:;
                                uint32_t t290 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                                gm_l24 = t290;
                            }
                            void * t291 = (void *)((uint8_t *)&F.l23);
                            gm_thpdbp3q7rdrc t292 = gm_l28;
                            gm_b0_1 t293 = gm_f_push_peh94vo((void *)NULL, cx, NULL, t291, t292);
                            if (gm_unw.kind) {
                                goto gm_ll261;
                            }
                            goto gm_lb36;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 33, 5);
                    }
gm_lb36:;
                }
gm_lb35:;
                uint64_t t294 = gm_l26;
                uint64_t t295 = (uint64_t)((uint64_t)t294 + (uint64_t)((uint64_t)1ULL));
                gm_l26 = t295;
            }
        }
        goto gm_ls296;
gm_ll261:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb33; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb35; }
        }
        goto gm_lad;
gm_ls296:;
gm_lb33:;
    }
    {
        uint64_t t297 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
        uint8_t t298 = ((t297 == ((uint64_t)0ULL)));
        if (t298) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        uint32_t t299 = gm_l24;
        uint8_t t300 = (!(t299 == ((uint32_t)4294967295ULL)));
        if (t300) {
            void * t301 = gm_l0;
            gm_b16_8 t302 = GM_LD(gm_b16_8, (((uint8_t *)t301) + 128));
            gm_l29 = t302;
            gm_l30 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t304 = gm_l30;
                    uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                    uint8_t t306 = (t304 < t305);
                    if (!t306) {
                        goto gm_lb40;
                    }
                    {
                        void * t307 = GM_LD(void *, ((uint8_t *)&gm_l29));
                        uint64_t t308 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                        uint64_t t309 = gm_l30;
                        {
                            {
                                uint32_t t310 = GM_LD(uint32_t, (((uint8_t *)t307) + (uintptr_t)t309 * 4));
                                gm_l31 = t310;
                                void * t311 = gm_l0;
                                uint32_t t312 = gm_l31;
                                void * t313 = gm_f_terminator_vfgmu2g(t311, t312);
                                gm_l32 = t313;
                                {
                                    {
                                        void * t314 = gm_l32;
                                        gm_t9qkh0rsooc8d t315 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t314));
                                        uint8_t t316 = GM_LD(uint8_t, (((uint8_t *)&t315) + 0));
                                        uint8_t t317 = (uint8_t)((t316 == ((uint8_t)78ULL)));
                                        if (!t317) {
                                            goto gm_lb46;
                                        }
                                        void * t318 = gm_l32;
                                        uint32_t t319 = GM_LD(uint32_t, (((uint8_t *)t318) + 8));
                                        uint8_t t320 = ((t319 == ((uint32_t)4294967295ULL)));
                                        gm_t9qkh0rsooc8d t321;
                                        GM_ST(uint8_t, ((uint8_t *)&t321 + 0), ((uint8_t)78ULL));
                                        if (t320) {
                                            gm_l94 = ((uint8_t)1);
                                        } else {
                                            void * t322 = gm_l32;
                                            uint32_t t323 = GM_LD(uint32_t, (((uint8_t *)t322) + 12));
                                            uint8_t t324 = (!(t323 == ((uint32_t)4294967295ULL)));
                                            gm_l94 = t324;
                                        }
                                        uint8_t t325 = gm_l94;
                                        if (t325) {
                                            gm_l93 = ((uint8_t)1);
                                        } else {
                                            void * t326 = gm_l32;
                                            gm_t9qkh0rsooc8d t327 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t326) + 1));
                                            uint8_t t328 = GM_LD(uint8_t, (((uint8_t *)&t327) + 0));
                                            uint8_t t329 = (uint8_t)(!(t328 == ((uint8_t)7ULL)));
                                            gm_t9qkh0rsooc8d t330;
                                            GM_ST(uint8_t, ((uint8_t *)&t330 + 0), ((uint8_t)7ULL));
                                            gm_l93 = t329;
                                        }
                                        uint8_t t331 = gm_l93;
                                        if (!t331) {
                                            goto gm_lb46;
                                        }
                                        F.ret = ((uint8_t)0);
                                        goto gm_fret;
                                    }
gm_lb46:;
                                }
gm_lb45:;
                                goto gm_lb43;
                            }
gm_lb44:;
                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 44, 9);
                        }
gm_lb43:;
                    }
gm_lb42:;
                    uint64_t t332 = gm_l30;
                    uint64_t t333 = (uint64_t)((uint64_t)t332 + (uint64_t)((uint64_t)1ULL));
                    gm_l30 = t333;
                }
            }
gm_lb40:;
        }
        void * t334 = gm_l0;
        uint32_t t335 = gm_f_new_block_9e7d5je((void *)NULL, cx, NULL, t334);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l33 = t335;
    }
    {
        void * t336 = gm_l0;
        void * t337 = (void *)(((uint8_t *)t336) + 128);
        uint32_t t338 = gm_l33;
        gm_b0_1 t339 = gm_f_insert_d2f3mei((void *)NULL, cx, NULL, t337, ((uint64_t)1ULL), t338);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t340 = gm_l0;
        void * t341 = GM_LD(void *, (((uint8_t *)t340) + 88));
        uint64_t t342 = GM_LD(uint64_t, ((((uint8_t *)t340) + 88) + 8));
        uint32_t t343 = gm_l33;
        if ((uintptr_t)t343 >= (uintptr_t)(t342)) gm_trap_index((uintptr_t)t343, t342, gm_srcdfduguk3l2aa, 52, 5);
        void * t344 = gm_l0;
        void * t345 = GM_LD(void *, (((uint8_t *)t344) + 88));
        uint64_t t346 = GM_LD(uint64_t, ((((uint8_t *)t344) + 88) + 8));
        uint32_t t347 = gm_l9;
        if ((uintptr_t)t347 >= (uintptr_t)(t346)) gm_trap_index((uintptr_t)t347, t346, gm_srcdfduguk3l2aa, 52, 27);
        uint8_t t348 = GM_LD(uint8_t, ((((uint8_t *)t345) + (uintptr_t)t347 * 88) + 80));
        GM_ST(uint8_t, ((((uint8_t *)t341) + (uintptr_t)t343 * 88) + 80), t348);
        gm_trqfvmjtt4sij t349;
        gm_f_list_go2qg0b((void *)&t349, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l34 = t349;
        gm_trqfvmjtt4sij t350;
        gm_f_list_go2qg0b((void *)&t350, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l35 = t350;
        void * t351 = gm_l0;
        void * t352 = GM_LD(void *, (((uint8_t *)t351) + 88));
        uint64_t t353 = GM_LD(uint64_t, ((((uint8_t *)t351) + 88) + 8));
        uint32_t t354 = gm_l9;
        if ((uintptr_t)t354 >= (uintptr_t)(t353)) gm_trap_index((uintptr_t)t354, t353, gm_srcdfduguk3l2aa, 55, 14);
        gm_b16_8 t355 = GM_LD(gm_b16_8, (((uint8_t *)t352) + (uintptr_t)t354 * 88));
        gm_l36 = t355;
        gm_l37 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t357 = gm_l37;
                uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                uint8_t t359 = (t357 < t358);
                if (!t359) {
                    goto gm_lb47;
                }
                {
                    void * t360 = GM_LD(void *, ((uint8_t *)&gm_l36));
                    uint64_t t361 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                    uint64_t t362 = gm_l37;
                    {
                        {
                            uint32_t t363 = GM_LD(uint32_t, (((uint8_t *)t360) + (uintptr_t)t362 * 4));
                            gm_l38 = t363;
                            void * t364 = gm_l0;
                            void * t365 = GM_LD(void *, (((uint8_t *)t364) + 8));
                            uint64_t t366 = GM_LD(uint64_t, ((((uint8_t *)t364) + 8) + 8));
                            uint32_t t367 = gm_l38;
                            if ((uintptr_t)t367 >= (uintptr_t)(t366)) gm_trap_index((uintptr_t)t367, t366, gm_srcdfduguk3l2aa, 55, 39);
                            gm_t9qkh0rsooc8d t368 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t365) + (uintptr_t)t367 * 40));
                            uint8_t t369 = GM_LD(uint8_t, (((uint8_t *)&t368) + 0));
                            uint8_t t370 = (uint8_t)((t369 == ((uint8_t)6ULL)));
                            gm_t9qkh0rsooc8d t371;
                            GM_ST(uint8_t, ((uint8_t *)&t371 + 0), ((uint8_t)6ULL));
                            if (t370) {
                                void * t372 = (void *)((uint8_t *)&F.l34);
                                uint32_t t373 = gm_l38;
                                gm_b0_1 t374 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t372, t373);
                                if (gm_unw.kind) {
                                    goto gm_ll356;
                                }
                            } else {
                                void * t375 = (void *)((uint8_t *)&F.l35);
                                uint32_t t376 = gm_l38;
                                gm_b0_1 t377 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t375, t376);
                                if (gm_unw.kind) {
                                    goto gm_ll356;
                                }
                            }
                            goto gm_lb50;
                        }
gm_lb51:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 55, 5);
                    }
gm_lb50:;
                }
gm_lb49:;
                uint64_t t378 = gm_l37;
                uint64_t t379 = (uint64_t)((uint64_t)t378 + (uint64_t)((uint64_t)1ULL));
                gm_l37 = t379;
            }
        }
        goto gm_ls380;
gm_ll356:;
        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb47; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb49; }
        }
        goto gm_lad;
gm_ls380:;
gm_lb47:;
        uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
        uint64_t r382; bool o383 = __builtin_add_overflow(t381, ((uint64_t)1ULL), &r382);
        if (o383) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 56, 11);
        uint64_t t384 = r382;
        if (!((uint64_t)(t384) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcdfduguk3l2aa, 56, 10);
        uint32_t t385 = (uint32_t)t384;
        gm_l39 = t385;
    }
    {
        void * t386 = gm_l0;
        uint64_t t387 = GM_LD(uint64_t, ((((uint8_t *)t386) + 8) + 8));
        gm_b16_8 t388 = gm_f_make_fill_bqbf5rp((void *)NULL, cx, NULL, t387, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ko9lbnen6i8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l40 = t388;
        gm_trqfvmjtt4sij t389;
        gm_f_list_go2qg0b((void *)&t389, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l41 = t389;
        gm_b16_8 t390 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
        gm_l42 = t390;
        gm_l43 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t392 = gm_l43;
                uint64_t t393 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                uint8_t t394 = (t392 < t393);
                if (!t394) {
                    goto gm_lb52;
                }
                {
                    void * t395 = GM_LD(void *, ((uint8_t *)&gm_l42));
                    uint64_t t396 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                    uint64_t t397 = gm_l43;
                    {
                        {
                            uint32_t t398 = GM_LD(uint32_t, (((uint8_t *)t395) + (uintptr_t)t397 * 4));
                            gm_l44 = t398;
                            {
                                void * t399 = gm_l0;
                                void * t400 = GM_LD(void *, (((uint8_t *)t399) + 8));
                                uint64_t t401 = GM_LD(uint64_t, ((((uint8_t *)t399) + 8) + 8));
                                uint32_t t402 = gm_l44;
                                if ((uintptr_t)t402 >= (uintptr_t)(t401)) gm_trap_index((uintptr_t)t402, t401, gm_srcdfduguk3l2aa, 60, 14);
                                memmove(((uint8_t *)&F.l45), (((uint8_t *)t400) + (uintptr_t)t402 * 40), 40);
                            }
                            void * t403 = gm_l0;
                            uint64_t t404 = GM_LD(uint64_t, ((((uint8_t *)t403) + 48) + 8));
                            if (!((uint64_t)(t404) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcdfduguk3l2aa, 61, 15);
                            uint32_t t405 = (uint32_t)t404;
                            gm_l46 = t405;
                            void * t406 = gm_l0;
                            void * t407 = (void *)(((uint8_t *)t406) + 48);
                            uint32_t t408 = gm_l44;
                            gm_b0_1 t409 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t407, t408);
                            if (gm_unw.kind) {
                                goto gm_ll391;
                            }
                            gm_b16_8 t410 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
                            gm_l47 = t410;
                            gm_l48 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t412 = gm_l48;
                                    uint64_t t413 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                    uint8_t t414 = (t412 < t413);
                                    if (!t414) {
                                        goto gm_lb57;
                                    }
                                    {
                                        void * t415 = GM_LD(void *, ((uint8_t *)&gm_l47));
                                        uint64_t t416 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                        uint64_t t417 = gm_l48;
                                        {
                                            {
                                                gm_thpdbp3q7rdrc t418 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)t415) + (uintptr_t)t417 * 16));
                                                gm_l49 = t418;
                                                void * t419 = gm_l0;
                                                void * t420 = (void *)(((uint8_t *)t419) + 48);
                                                void * t421 = gm_l0;
                                                void * t422 = GM_LD(void *, (((uint8_t *)t421) + 48));
                                                uint64_t t423 = GM_LD(uint64_t, ((((uint8_t *)t421) + 48) + 8));
                                                void * t424 = gm_l0;
                                                void * t425 = GM_LD(void *, (((uint8_t *)t424) + 8));
                                                uint64_t t426 = GM_LD(uint64_t, ((((uint8_t *)t424) + 8) + 8));
                                                uint32_t t427 = GM_LD(uint32_t, (((uint8_t *)&gm_l49) + 4));
                                                if ((uintptr_t)t427 >= (uintptr_t)(t426)) gm_trap_index((uintptr_t)t427, t426, gm_srcdfduguk3l2aa, 63, 45);
                                                uint32_t t428 = GM_LD(uint32_t, ((((uint8_t *)t425) + (uintptr_t)t427 * 40) + 20));
                                                uint32_t t429 = GM_LD(uint32_t, (((uint8_t *)&F.l45) + 20));
                                                uint32_t r430; bool o431 = __builtin_add_overflow(t428, t429, &r430);
                                                if (o431) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 63, 45);
                                                uint32_t t432 = r430;
                                                if ((uintptr_t)t432 >= (uintptr_t)(t423)) gm_trap_index((uintptr_t)t432, t423, gm_srcdfduguk3l2aa, 63, 38);
                                                uint32_t t433 = GM_LD(uint32_t, (((uint8_t *)t422) + (uintptr_t)t432 * 4));
                                                uint32_t t434 = (uint32_t)~((uint32_t)3758096384ULL);
                                                uint32_t t435 = (uint32_t)(t433 & t434);
                                                gm_b0_1 t436 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t420, t435);
                                                if (gm_unw.kind) {
                                                    goto gm_ll411;
                                                }
                                                goto gm_lb60;
                                            }
gm_lb61:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 63, 9);
                                        }
gm_lb60:;
                                    }
gm_lb59:;
                                    uint64_t t437 = gm_l48;
                                    uint64_t t438 = (uint64_t)((uint64_t)t437 + (uint64_t)((uint64_t)1ULL));
                                    gm_l48 = t438;
                                }
                            }
                            goto gm_ls439;
gm_ll411:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 10) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb57; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb59; }
                            }
                            goto gm_ll391;
gm_ls439:;
gm_lb57:;
                            {
                                void * t440 = gm_l0;
                                void * t441 = gm_l0;
                                uint32_t t442 = gm_l44;
                                gm_t9qkh0rsooc8d t443;
                                GM_ST(uint8_t, ((uint8_t *)&t443 + 0), ((uint8_t)7ULL));
                                gm_t9qkh0rsooc8d t444 = gm_f_phi_type_vjj049l(t441, t442);
                                gm_t9qkh0rsooc8d t445 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t446 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t447 = gm_l46;
                                uint32_t t448 = gm_l39;
                                gm_tv02ib90236ti t449;
                                GM_ST(uint8_t, (uint8_t *)&t449 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t449 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t449 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t449 + 0), t443);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t449 + 1), t444);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t449 + 2), t445);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t449 + 3), t446);
                                GM_ST(uint8_t, ((uint8_t *)&t449 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 20), t447);
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 24), t448);
                                GM_ST(int64_t, ((uint8_t *)&t449 + 32), ((int64_t)0LL));
                                uint32_t t450 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t440, &t449);
                                if (gm_unw.kind) {
                                    goto gm_ll391;
                                }
                                gm_l50 = t450;
                            }
                            void * t451 = GM_LD(void *, ((uint8_t *)&F.l40));
                            uint64_t t452 = GM_LD(uint64_t, (((uint8_t *)&F.l40) + 8));
                            uint32_t t453 = gm_l44;
                            if ((uintptr_t)t453 >= (uintptr_t)(t452)) gm_trap_index((uintptr_t)t453, t452, gm_srcdfduguk3l2aa, 65, 9);
                            uint32_t t454 = gm_l50;
                            GM_ST(uint32_t, (((uint8_t *)t451) + (uintptr_t)t453 * 4), t454);
                            void * t455 = (void *)((uint8_t *)&F.l41);
                            uint32_t t456 = gm_l50;
                            gm_b0_1 t457 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t455, t456);
                            if (gm_unw.kind) {
                                goto gm_ll391;
                            }
                            goto gm_lb55;
                        }
gm_lb56:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 59, 5);
                    }
gm_lb55:;
                }
gm_lb54:;
                uint64_t t458 = gm_l43;
                uint64_t t459 = (uint64_t)((uint64_t)t458 + (uint64_t)((uint64_t)1ULL));
                gm_l43 = t459;
            }
        }
        goto gm_ls460;
gm_ll391:;
        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb52; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb54; }
        }
        goto gm_lad;
gm_ls460:;
gm_lb52:;
    }
    {
        gm_l51 = ((uint32_t)4294967295ULL);
        gm_l52 = ((uint32_t)4294967295ULL);
        uint32_t t461 = gm_l24;
        uint8_t t462 = (!(t461 == ((uint32_t)4294967295ULL)));
        if (t462) {
            {
                void * t463 = gm_l0;
                gm_t9qkh0rsooc8d t464 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                gm_t9qkh0rsooc8d t465 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                gm_t9qkh0rsooc8d t466 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                void * t467 = gm_l0;
                void * t468 = GM_LD(void *, (((uint8_t *)t467) + 8));
                uint64_t t469 = GM_LD(uint64_t, ((((uint8_t *)t467) + 8) + 8));
                uint32_t t470 = gm_l24;
                if ((uintptr_t)t470 >= (uintptr_t)(t469)) gm_trap_index((uintptr_t)t470, t469, gm_srcdfduguk3l2aa, 71, 57);
                gm_t9qkh0rsooc8d t471 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t468) + (uintptr_t)t470 * 40));
                gm_t9qkh0rsooc8d t472;
                GM_ST(uint8_t, ((uint8_t *)&t472 + 0), ((uint8_t)1ULL));
                int64_t t473 = gm_f_neutral_ukilf7c(t471);
                gm_tv02ib90236ti t474;
                GM_ST(uint8_t, (uint8_t *)&t474 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t474 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t474 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t474 + 0), t472);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t474 + 1), t464);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t474 + 2), t465);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t474 + 3), t466);
                GM_ST(uint8_t, ((uint8_t *)&t474 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 8), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 12), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 20), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 24), ((uint32_t)0ULL));
                GM_ST(int64_t, ((uint8_t *)&t474 + 32), t473);
                uint32_t t475 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t463, &t474);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l51 = t475;
            }
            void * t476 = (void *)((uint8_t *)&F.l34);
            uint32_t t477 = gm_l51;
            gm_b0_1 t478 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t476, t477);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t479 = gm_l0;
            uint64_t t480 = GM_LD(uint64_t, ((((uint8_t *)t479) + 48) + 8));
            if (!((uint64_t)(t480) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcdfduguk3l2aa, 73, 15);
            uint32_t t481 = (uint32_t)t480;
            gm_l53 = t481;
            void * t482 = gm_l0;
            void * t483 = (void *)(((uint8_t *)t482) + 48);
            uint32_t t484 = gm_l51;
            gm_b0_1 t485 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t483, t484);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t486 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
            gm_l54 = t486;
            gm_l55 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t488 = gm_l55;
                    uint64_t t489 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                    uint8_t t490 = (t488 < t489);
                    if (!t490) {
                        goto gm_lb62;
                    }
                    {
                        void * t491 = GM_LD(void *, ((uint8_t *)&gm_l54));
                        uint64_t t492 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                        uint64_t t493 = gm_l55;
                        {
                            {
                                void * t494 = gm_l0;
                                void * t495 = (void *)(((uint8_t *)t494) + 48);
                                gm_b0_1 t496 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t495, ((uint32_t)4294967295ULL));
                                if (gm_unw.kind) {
                                    goto gm_ll487;
                                }
                                goto gm_lb65;
                            }
gm_lb66:;
                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 75, 9);
                        }
gm_lb65:;
                    }
gm_lb64:;
                    uint64_t t497 = gm_l55;
                    uint64_t t498 = (uint64_t)((uint64_t)t497 + (uint64_t)((uint64_t)1ULL));
                    gm_l55 = t498;
                }
            }
            goto gm_ls499;
gm_ll487:;
            if (gm_unw.frame == &F.h && gm_unw.label == 11) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb62; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb64; }
            }
            goto gm_lad;
gm_ls499:;
gm_lb62:;
            {
                void * t500 = gm_l0;
                gm_t9qkh0rsooc8d t501 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                gm_t9qkh0rsooc8d t502 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                gm_t9qkh0rsooc8d t503 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                uint32_t t504 = gm_l53;
                uint32_t t505 = gm_l39;
                gm_t9qkh0rsooc8d t506;
                GM_ST(uint8_t, ((uint8_t *)&t506 + 0), ((uint8_t)7ULL));
                gm_tv02ib90236ti t507;
                GM_ST(uint8_t, (uint8_t *)&t507 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t507 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t507 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t507 + 0), t506);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t507 + 1), t501);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t507 + 2), t502);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t507 + 3), t503);
                GM_ST(uint8_t, ((uint8_t *)&t507 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t507 + 8), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t507 + 12), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t507 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t507 + 20), t504);
                GM_ST(uint32_t, ((uint8_t *)&t507 + 24), t505);
                GM_ST(int64_t, ((uint8_t *)&t507 + 32), ((int64_t)0LL));
                uint32_t t508 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t500, &t507);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l52 = t508;
            }
            void * t509 = (void *)((uint8_t *)&F.l41);
            uint32_t t510 = gm_l52;
            gm_b0_1 t511 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t509, t510);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        void * t512 = (void *)((uint8_t *)&F.l34);
        void * t513 = gm_l0;
        gm_t9qkh0rsooc8d t514 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t515 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t516 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t517 = gm_l33;
        gm_t9qkh0rsooc8d t518;
        GM_ST(uint8_t, ((uint8_t *)&t518 + 0), ((uint8_t)72ULL));
        gm_tv02ib90236ti t519;
        GM_ST(uint8_t, (uint8_t *)&t519 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t519 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t519 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t519 + 0), t518);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t519 + 1), t514);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t519 + 2), t515);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t519 + 3), t516);
        GM_ST(uint8_t, ((uint8_t *)&t519 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t519 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t519 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t519 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t519 + 20), t517);
        GM_ST(uint32_t, ((uint8_t *)&t519 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t519 + 32), ((int64_t)0LL));
        uint32_t t520 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t513, &t519);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t521 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t512, t520);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t522 = gm_l0;
        void * t523 = GM_LD(void *, (((uint8_t *)t522) + 88));
        uint64_t t524 = GM_LD(uint64_t, ((((uint8_t *)t522) + 88) + 8));
        uint32_t t525 = gm_l9;
        if ((uintptr_t)t525 >= (uintptr_t)(t524)) gm_trap_index((uintptr_t)t525, t524, gm_srcdfduguk3l2aa, 80, 5);
        memmove((((uint8_t *)t523) + (uintptr_t)t525 * 88), ((uint8_t *)&F.l34), 40);
        void * t526 = (void *)((uint8_t *)&F.l41);
        gm_b16_8 t527 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
        gm_b16_8 t528 = GM_LD(gm_b16_8, ((uint8_t *)&t527));
        gm_b0_1 t529 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t526, t528);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t530 = gm_l0;
        void * t531 = GM_LD(void *, (((uint8_t *)t530) + 88));
        uint64_t t532 = GM_LD(uint64_t, ((((uint8_t *)t530) + 88) + 8));
        uint32_t t533 = gm_l33;
        if ((uintptr_t)t533 >= (uintptr_t)(t532)) gm_trap_index((uintptr_t)t533, t532, gm_srcdfduguk3l2aa, 82, 5);
        memmove((((uint8_t *)t531) + (uintptr_t)t533 * 88), ((uint8_t *)&F.l41), 40);
        void * t534 = gm_l0;
        gm_b16_8 t535 = GM_LD(gm_b16_8, (((uint8_t *)t534) + 128));
        gm_l56 = t535;
        gm_l57 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t537 = gm_l57;
                uint64_t t538 = GM_LD(uint64_t, (((uint8_t *)&gm_l56) + 8));
                uint8_t t539 = (t537 < t538);
                if (!t539) {
                    goto gm_lb67;
                }
                {
                    void * t540 = GM_LD(void *, ((uint8_t *)&gm_l56));
                    uint64_t t541 = GM_LD(uint64_t, (((uint8_t *)&gm_l56) + 8));
                    uint64_t t542 = gm_l57;
                    {
                        {
                            uint32_t t543 = GM_LD(uint32_t, (((uint8_t *)t540) + (uintptr_t)t542 * 4));
                            gm_l58 = t543;
                            gm_l60 = ((uint64_t)0ULL);
                            void * t544 = gm_l0;
                            void * t545 = GM_LD(void *, (((uint8_t *)t544) + 88));
                            uint64_t t546 = GM_LD(uint64_t, ((((uint8_t *)t544) + 88) + 8));
                            uint32_t t547 = gm_l58;
                            if ((uintptr_t)t547 >= (uintptr_t)(t546)) gm_trap_index((uintptr_t)t547, t546, gm_srcdfduguk3l2aa, 84, 36);
                            uint64_t t548 = GM_LD(uint64_t, (((((uint8_t *)t545) + (uintptr_t)t547 * 88) + 40) + 8));
                            gm_l59 = t548;
                            {
                                for (;;) {
                                    uint64_t t550 = gm_l60;
                                    uint64_t t551 = gm_l59;
                                    uint8_t t552 = (t550 < t551);
                                    if (!t552) {
                                        goto gm_lb72;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t553 = gm_l60;
                                                gm_l61 = t553;
                                                void * t554 = gm_l0;
                                                void * t555 = GM_LD(void *, (((uint8_t *)t554) + 88));
                                                uint64_t t556 = GM_LD(uint64_t, ((((uint8_t *)t554) + 88) + 8));
                                                uint32_t t557 = gm_l58;
                                                if ((uintptr_t)t557 >= (uintptr_t)(t556)) gm_trap_index((uintptr_t)t557, t556, gm_srcdfduguk3l2aa, 84, 63);
                                                void * t558 = GM_LD(void *, ((((uint8_t *)t555) + (uintptr_t)t557 * 88) + 40));
                                                uint64_t t559 = GM_LD(uint64_t, (((((uint8_t *)t555) + (uintptr_t)t557 * 88) + 40) + 8));
                                                uint64_t t560 = gm_l61;
                                                if ((uintptr_t)t560 >= (uintptr_t)(t559)) gm_trap_index((uintptr_t)t560, t559, gm_srcdfduguk3l2aa, 84, 63);
                                                uint32_t t561 = GM_LD(uint32_t, (((uint8_t *)t558) + (uintptr_t)t560 * 4));
                                                uint32_t t562 = gm_l9;
                                                uint8_t t563 = ((t561 == t562));
                                                if (t563) {
                                                    void * t564 = gm_l0;
                                                    void * t565 = GM_LD(void *, (((uint8_t *)t564) + 88));
                                                    uint64_t t566 = GM_LD(uint64_t, ((((uint8_t *)t564) + 88) + 8));
                                                    uint32_t t567 = gm_l58;
                                                    if ((uintptr_t)t567 >= (uintptr_t)(t566)) gm_trap_index((uintptr_t)t567, t566, gm_srcdfduguk3l2aa, 84, 95);
                                                    void * t568 = GM_LD(void *, ((((uint8_t *)t565) + (uintptr_t)t567 * 88) + 40));
                                                    uint64_t t569 = GM_LD(uint64_t, (((((uint8_t *)t565) + (uintptr_t)t567 * 88) + 40) + 8));
                                                    uint64_t t570 = gm_l61;
                                                    if ((uintptr_t)t570 >= (uintptr_t)(t569)) gm_trap_index((uintptr_t)t570, t569, gm_srcdfduguk3l2aa, 84, 95);
                                                    uint32_t t571 = gm_l33;
                                                    GM_ST(uint32_t, (((uint8_t *)t568) + (uintptr_t)t570 * 4), t571);
                                                }
                                                goto gm_lb75;
                                            }
gm_lb76:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 84, 24);
                                        }
gm_lb75:;
                                    }
gm_lb74:;
                                    uint64_t t572 = gm_l60;
                                    uint64_t t573 = (uint64_t)((uint64_t)t572 + (uint64_t)((uint64_t)1ULL));
                                    gm_l60 = t573;
                                }
                            }
gm_lb72:;
                            goto gm_lb70;
                        }
gm_lb71:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 84, 5);
                    }
gm_lb70:;
                }
gm_lb69:;
                uint64_t t574 = gm_l57;
                uint64_t t575 = (uint64_t)((uint64_t)t574 + (uint64_t)((uint64_t)1ULL));
                gm_l57 = t575;
            }
        }
gm_lb67:;
    }
    {
        void * t576 = gm_l0;
        void * t577 = GM_LD(void *, (((uint8_t *)t576) + 88));
        uint64_t t578 = GM_LD(uint64_t, ((((uint8_t *)t576) + 88) + 8));
        uint32_t t579 = gm_l33;
        if ((uintptr_t)t579 >= (uintptr_t)(t578)) gm_trap_index((uintptr_t)t579, t578, gm_srcdfduguk3l2aa, 85, 5);
        void * t580 = (void *)((((uint8_t *)t577) + (uintptr_t)t579 * 88) + 40);
        uint32_t t581 = gm_l9;
        gm_b0_1 t582 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t580, t581);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t583 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
        gm_l62 = t583;
        gm_l63 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t585 = gm_l63;
                uint64_t t586 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                uint8_t t587 = (t585 < t586);
                if (!t587) {
                    goto gm_lb77;
                }
                {
                    void * t588 = GM_LD(void *, ((uint8_t *)&gm_l62));
                    uint64_t t589 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                    uint64_t t590 = gm_l63;
                    {
                        {
                            gm_thpdbp3q7rdrc t591 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)t588) + (uintptr_t)t590 * 16));
                            gm_l64 = t591;
                            void * t592 = gm_l0;
                            void * t593 = GM_LD(void *, (((uint8_t *)t592) + 88));
                            uint64_t t594 = GM_LD(uint64_t, ((((uint8_t *)t592) + 88) + 8));
                            uint32_t t595 = gm_l33;
                            if ((uintptr_t)t595 >= (uintptr_t)(t594)) gm_trap_index((uintptr_t)t595, t594, gm_srcdfduguk3l2aa, 86, 22);
                            void * t596 = (void *)((((uint8_t *)t593) + (uintptr_t)t595 * 88) + 40);
                            uint32_t t597 = GM_LD(uint32_t, ((uint8_t *)&gm_l64));
                            gm_b0_1 t598 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t596, t597);
                            if (gm_unw.kind) {
                                goto gm_ll584;
                            }
                            goto gm_lb80;
                        }
gm_lb81:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 86, 5);
                    }
gm_lb80:;
                }
gm_lb79:;
                uint64_t t599 = gm_l63;
                uint64_t t600 = (uint64_t)((uint64_t)t599 + (uint64_t)((uint64_t)1ULL));
                gm_l63 = t600;
            }
        }
        goto gm_ls601;
gm_ll584:;
        if (gm_unw.frame == &F.h && gm_unw.label == 14) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb77; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb79; }
        }
        goto gm_lad;
gm_ls601:;
gm_lb77:;
        uint32_t t602 = gm_l24;
        uint8_t t603 = (!(t602 == ((uint32_t)4294967295ULL)));
        if (t603) {
            void * t604 = gm_l0;
            gm_b16_8 t605 = GM_LD(gm_b16_8, (((uint8_t *)t604) + 128));
            gm_l65 = t605;
            gm_l66 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t607 = gm_l66;
                    uint64_t t608 = GM_LD(uint64_t, (((uint8_t *)&gm_l65) + 8));
                    uint8_t t609 = (t607 < t608);
                    if (!t609) {
                        goto gm_lb82;
                    }
                    {
                        void * t610 = GM_LD(void *, ((uint8_t *)&gm_l65));
                        uint64_t t611 = GM_LD(uint64_t, (((uint8_t *)&gm_l65) + 8));
                        uint64_t t612 = gm_l66;
                        {
                            {
                                uint32_t t613 = GM_LD(uint32_t, (((uint8_t *)t610) + (uintptr_t)t612 * 4));
                                gm_l67 = t613;
                                void * t614 = gm_l0;
                                uint32_t t615 = gm_l67;
                                void * t616 = gm_f_terminator_vfgmu2g(t614, t615);
                                gm_l68 = t616;
                                void * t617 = gm_l68;
                                gm_t9qkh0rsooc8d t618 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t617));
                                uint8_t t619 = GM_LD(uint8_t, (((uint8_t *)&t618) + 0));
                                uint8_t t620 = (uint8_t)(!(t619 == ((uint8_t)78ULL)));
                                gm_t9qkh0rsooc8d t621;
                                GM_ST(uint8_t, ((uint8_t *)&t621 + 0), ((uint8_t)78ULL));
                                if (t620) {
                                    goto gm_lb84;
                                }
                                void * t622 = gm_l68;
                                uint32_t t623 = GM_LD(uint32_t, (((uint8_t *)t622) + 8));
                                gm_l69 = t623;
                                void * t624 = gm_l0;
                                void * t625 = GM_LD(void *, (((uint8_t *)t624) + 88));
                                uint64_t t626 = GM_LD(uint64_t, ((((uint8_t *)t624) + 88) + 8));
                                uint32_t t627 = gm_l67;
                                if ((uintptr_t)t627 >= (uintptr_t)(t626)) gm_trap_index((uintptr_t)t627, t626, gm_srcdfduguk3l2aa, 93, 21);
                                void * t628 = (void *)(((uint8_t *)t625) + (uintptr_t)t627 * 88);
                                gm_t9805qtonbsag t629 = gm_f_pop_570g79n(t628);
                                gm_l95 = t629;
                                uint8_t t630 = (uint8_t)((((uint8_t *)&gm_l95))[4] != 0);
                                if (!t630) gm_trap("unwrap of null", gm_srcdfduguk3l2aa, 93, 21);
                                uint32_t t631 = GM_LD(uint32_t, ((uint8_t *)&gm_l95));
                                gm_l70 = t631;
                                void * t632 = gm_l0;
                                void * t633 = gm_l0;
                                void * t634 = GM_LD(void *, (((uint8_t *)t633) + 8));
                                uint64_t t635 = GM_LD(uint64_t, ((((uint8_t *)t633) + 8) + 8));
                                uint32_t t636 = gm_l24;
                                if ((uintptr_t)t636 >= (uintptr_t)(t635)) gm_trap_index((uintptr_t)t636, t635, gm_srcdfduguk3l2aa, 94, 38);
                                gm_t9qkh0rsooc8d t637 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t634) + (uintptr_t)t636 * 40));
                                gm_t9qkh0rsooc8d t638 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                gm_t9qkh0rsooc8d t639 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t640 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t641 = gm_l52;
                                uint32_t t642 = gm_l69;
                                gm_tv02ib90236ti t643;
                                GM_ST(uint8_t, (uint8_t *)&t643 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t643 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t643 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t643 + 0), t637);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t643 + 1), t638);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t643 + 2), t639);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t643 + 3), t640);
                                GM_ST(uint8_t, ((uint8_t *)&t643 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 8), t641);
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 12), t642);
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t643 + 32), ((int64_t)0LL));
                                uint32_t t644 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t632, &t643);
                                if (gm_unw.kind) {
                                    goto gm_ll606;
                                }
                                gm_l71 = t644;
                                void * t645 = gm_l0;
                                void * t646 = GM_LD(void *, (((uint8_t *)t645) + 88));
                                uint64_t t647 = GM_LD(uint64_t, ((((uint8_t *)t645) + 88) + 8));
                                uint32_t t648 = gm_l67;
                                if ((uintptr_t)t648 >= (uintptr_t)(t647)) gm_trap_index((uintptr_t)t648, t647, gm_srcdfduguk3l2aa, 95, 13);
                                void * t649 = (void *)(((uint8_t *)t646) + (uintptr_t)t648 * 88);
                                uint32_t t650 = gm_l71;
                                gm_b0_1 t651 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t649, t650);
                                if (gm_unw.kind) {
                                    goto gm_ll606;
                                }
                                void * t652 = gm_l0;
                                void * t653 = GM_LD(void *, (((uint8_t *)t652) + 88));
                                uint64_t t654 = GM_LD(uint64_t, ((((uint8_t *)t652) + 88) + 8));
                                uint32_t t655 = gm_l67;
                                if ((uintptr_t)t655 >= (uintptr_t)(t654)) gm_trap_index((uintptr_t)t655, t654, gm_srcdfduguk3l2aa, 96, 13);
                                void * t656 = (void *)(((uint8_t *)t653) + (uintptr_t)t655 * 88);
                                uint32_t t657 = gm_l70;
                                gm_b0_1 t658 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t656, t657);
                                if (gm_unw.kind) {
                                    goto gm_ll606;
                                }
                                void * t659 = gm_l0;
                                void * t660 = GM_LD(void *, (((uint8_t *)t659) + 8));
                                uint64_t t661 = GM_LD(uint64_t, ((((uint8_t *)t659) + 8) + 8));
                                uint32_t t662 = gm_l70;
                                if ((uintptr_t)t662 >= (uintptr_t)(t661)) gm_trap_index((uintptr_t)t662, t661, gm_srcdfduguk3l2aa, 97, 13);
                                uint32_t t663 = gm_l71;
                                GM_ST(uint32_t, ((((uint8_t *)t660) + (uintptr_t)t662 * 40) + 8), t663);
                                goto gm_lb85;
                            }
gm_lb86:;
                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 89, 9);
                        }
gm_lb85:;
                    }
gm_lb84:;
                    uint64_t t664 = gm_l66;
                    uint64_t t665 = (uint64_t)((uint64_t)t664 + (uint64_t)((uint64_t)1ULL));
                    gm_l66 = t665;
                }
            }
            goto gm_ls666;
gm_ll606:;
            if (gm_unw.frame == &F.h && gm_unw.label == 15) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb82; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb84; }
            }
            goto gm_lad;
gm_ls666:;
gm_lb82:;
        }
    }
    {
        gm_b16_8 t667 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
        gm_b16_8 t668 = GM_LD(gm_b16_8, ((uint8_t *)&t667));
        gm_l72 = t668;
        gm_l73 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t670 = gm_l73;
                uint64_t t671 = GM_LD(uint64_t, (((uint8_t *)&gm_l72) + 8));
                uint8_t t672 = (t670 < t671);
                if (!t672) {
                    goto gm_lb87;
                }
                {
                    uint64_t t673 = gm_l73;
                    void * t674 = GM_LD(void *, ((uint8_t *)&gm_l72));
                    uint64_t t675 = GM_LD(uint64_t, (((uint8_t *)&gm_l72) + 8));
                    uint64_t t676 = gm_l73;
                    gm_thpdbp3q7rdrc t677 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)t674) + (uintptr_t)t676 * 16));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l96 + 0), t673);
                    GM_ST(gm_thpdbp3q7rdrc, ((uint8_t *)&gm_l96 + 8), t677);
                    {
                        {
                            uint64_t t678 = GM_LD(uint64_t, ((uint8_t *)&gm_l96));
                            gm_l74 = t678;
                            gm_thpdbp3q7rdrc t679 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)&gm_l96) + 8));
                            gm_l75 = t679;
                            void * t680 = gm_l0;
                            void * t681 = GM_LD(void *, (((uint8_t *)t680) + 88));
                            uint64_t t682 = GM_LD(uint64_t, ((((uint8_t *)t680) + 88) + 8));
                            uint32_t t683 = GM_LD(uint32_t, ((uint8_t *)&gm_l75));
                            if ((uintptr_t)t683 >= (uintptr_t)(t682)) gm_trap_index((uintptr_t)t683, t682, gm_srcdfduguk3l2aa, 101, 16);
                            void * t684 = (void *)(((uint8_t *)t681) + (uintptr_t)t683 * 88);
                            gm_l76 = t684;
                            void * t685 = gm_l76;
                            gm_t9805qtonbsag t686 = gm_f_pop_570g79n(t685);
                            uint32_t t687 = gm_l24;
                            uint8_t t688 = (!(t687 == ((uint32_t)4294967295ULL)));
                            if (t688) {
                                uint32_t t689 = gm_l52;
                                gm_l77 = t689;
                                uint32_t t690 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 8));
                                uint8_t t691 = (!(t690 == ((uint32_t)4294967295ULL)));
                                if (t691) {
                                    {
                                        void * t692 = gm_l0;
                                        void * t693 = GM_LD(void *, (((uint8_t *)t692) + 8));
                                        uint64_t t694 = GM_LD(uint64_t, ((((uint8_t *)t692) + 8) + 8));
                                        uint32_t t695 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 8));
                                        if ((uintptr_t)t695 >= (uintptr_t)(t694)) gm_trap_index((uintptr_t)t695, t694, gm_srcdfduguk3l2aa, 106, 22);
                                        memmove(((uint8_t *)&F.l78), (((uint8_t *)t693) + (uintptr_t)t695 * 40), 40);
                                    }
                                    {
                                        void * t696 = gm_l0;
                                        gm_t9qkh0rsooc8d t697 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l78));
                                        gm_t9qkh0rsooc8d t698 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                        gm_t9qkh0rsooc8d t699 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                        gm_t9qkh0rsooc8d t700 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                        uint32_t t701 = gm_l52;
                                        uint32_t t702 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 12));
                                        uint32_t t703 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 12));
                                        uint8_t t704 = ((t703 == ((uint32_t)4294967295ULL)));
                                        if (t704) {
                                            int64_t t705 = GM_LD(int64_t, (((uint8_t *)&F.l78) + 32));
                                            gm_l97 = t705;
                                        } else {
                                            gm_l97 = ((int64_t)0LL);
                                        }
                                        int64_t t706 = gm_l97;
                                        gm_tv02ib90236ti t707;
                                        GM_ST(uint8_t, (uint8_t *)&t707 + 5, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t707 + 6, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t707 + 28, 0);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 0), t697);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 1), t698);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 2), t699);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 3), t700);
                                        GM_ST(uint8_t, ((uint8_t *)&t707 + 4), ((uint8_t)1ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 8), t701);
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 12), t702);
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 16), ((uint32_t)4294967295ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 20), ((uint32_t)0ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 24), ((uint32_t)0ULL));
                                        GM_ST(int64_t, ((uint8_t *)&t707 + 32), t706);
                                        uint32_t t708 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t696, &t707);
                                        if (gm_unw.kind) {
                                            goto gm_ll669;
                                        }
                                        gm_l77 = t708;
                                    }
                                    void * t709 = gm_l76;
                                    uint32_t t710 = gm_l77;
                                    gm_b0_1 t711 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t709, t710);
                                    if (gm_unw.kind) {
                                        goto gm_ll669;
                                    }
                                }
                                void * t712 = gm_l0;
                                void * t713 = GM_LD(void *, (((uint8_t *)t712) + 48));
                                uint64_t t714 = GM_LD(uint64_t, ((((uint8_t *)t712) + 48) + 8));
                                void * t715 = gm_l0;
                                void * t716 = GM_LD(void *, (((uint8_t *)t715) + 8));
                                uint64_t t717 = GM_LD(uint64_t, ((((uint8_t *)t715) + 8) + 8));
                                uint32_t t718 = gm_l52;
                                if ((uintptr_t)t718 >= (uintptr_t)(t717)) gm_trap_index((uintptr_t)t718, t717, gm_srcdfduguk3l2aa, 110, 20);
                                uint32_t t719 = GM_LD(uint32_t, ((((uint8_t *)t716) + (uintptr_t)t718 * 40) + 20));
                                uint64_t t720 = gm_l74;
                                uint64_t r721; bool o722 = __builtin_add_overflow(t720, ((uint64_t)1ULL), &r721);
                                if (o722) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 110, 39);
                                uint64_t t723 = r721;
                                if (!((uint64_t)(t723) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcdfduguk3l2aa, 110, 38);
                                uint32_t t724 = (uint32_t)t723;
                                uint32_t r725; bool o726 = __builtin_add_overflow(t719, t724, &r725);
                                if (o726) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 110, 20);
                                uint32_t t727 = r725;
                                if ((uintptr_t)t727 >= (uintptr_t)(t714)) gm_trap_index((uintptr_t)t727, t714, gm_srcdfduguk3l2aa, 110, 13);
                                uint32_t t728 = gm_l77;
                                GM_ST(uint32_t, (((uint8_t *)t713) + (uintptr_t)t727 * 4), t728);
                            }
                            {
                                void * t729 = gm_l76;
                                void * t730 = gm_l0;
                                gm_t9qkh0rsooc8d t731 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                gm_t9qkh0rsooc8d t732 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t733 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t734 = gm_l33;
                                gm_t9qkh0rsooc8d t735;
                                GM_ST(uint8_t, ((uint8_t *)&t735 + 0), ((uint8_t)72ULL));
                                gm_tv02ib90236ti t736;
                                GM_ST(uint8_t, (uint8_t *)&t736 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t736 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t736 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t736 + 0), t735);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t736 + 1), t731);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t736 + 2), t732);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t736 + 3), t733);
                                GM_ST(uint8_t, ((uint8_t *)&t736 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 20), t734);
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t736 + 32), ((int64_t)0LL));
                                uint32_t t737 = gm_f_new_ins_0iqo16j((void *)NULL, cx, NULL, t730, &t736);
                                if (gm_unw.kind) {
                                    goto gm_ll669;
                                }
                                gm_b0_1 t738 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t729, t737);
                                if (gm_unw.kind) {
                                    goto gm_ll669;
                                }
                            }
                            {
                                void * t739 = gm_l0;
                                void * t740 = GM_LD(void *, (((uint8_t *)t739) + 8));
                                uint64_t t741 = GM_LD(uint64_t, ((((uint8_t *)t739) + 8) + 8));
                                uint32_t t742 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 4));
                                if ((uintptr_t)t742 >= (uintptr_t)(t741)) gm_trap_index((uintptr_t)t742, t741, gm_srcdfduguk3l2aa, 114, 9);
                                gm_t9qkh0rsooc8d t743 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                gm_t9qkh0rsooc8d t744 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t745 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                gm_t9qkh0rsooc8d t746;
                                GM_ST(uint8_t, ((uint8_t *)&t746 + 0), ((uint8_t)1ULL));
                                gm_tv02ib90236ti t747;
                                GM_ST(uint8_t, (uint8_t *)&t747 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t747 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t747 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t747 + 0), t746);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t747 + 1), t743);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t747 + 2), t744);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t747 + 3), t745);
                                GM_ST(uint8_t, ((uint8_t *)&t747 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t747 + 32), ((int64_t)0LL));
                                GM_ST(gm_tv02ib90236ti, (((uint8_t *)t740) + (uintptr_t)t742 * 40), t747);
                            }
                            goto gm_lb90;
                        }
gm_lb91:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 100, 5);
                    }
gm_lb90:;
                }
gm_lb89:;
                uint64_t t748 = gm_l73;
                uint64_t t749 = (uint64_t)((uint64_t)t748 + (uint64_t)((uint64_t)1ULL));
                gm_l73 = t749;
            }
        }
        goto gm_ls750;
gm_ll669:;
        if (gm_unw.frame == &F.h && gm_unw.label == 16) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb87; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb89; }
        }
        goto gm_lad;
gm_ls750:;
gm_lb87:;
    }
    {
        gm_closure t751 = ((gm_closure){(void *)gm_f_now_3avmp4t, (void *)&F.h, cx});
        gm_l79 = t751;
        void * t752 = gm_l0;
        gm_b16_8 t753 = GM_LD(gm_b16_8, (((uint8_t *)t752) + 128));
        gm_l80 = t753;
        gm_l81 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t755 = gm_l81;
                uint64_t t756 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                uint8_t t757 = (t755 < t756);
                if (!t757) {
                    goto gm_lb92;
                }
                {
                    void * t758 = GM_LD(void *, ((uint8_t *)&gm_l80));
                    uint64_t t759 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                    uint64_t t760 = gm_l81;
                    {
                        {
                            uint32_t t761 = GM_LD(uint32_t, (((uint8_t *)t758) + (uintptr_t)t760 * 4));
                            gm_l82 = t761;
                            void * t762 = gm_l0;
                            void * t763 = GM_LD(void *, (((uint8_t *)t762) + 88));
                            uint64_t t764 = GM_LD(uint64_t, ((((uint8_t *)t762) + 88) + 8));
                            uint32_t t765 = gm_l82;
                            if ((uintptr_t)t765 >= (uintptr_t)(t764)) gm_trap_index((uintptr_t)t765, t764, gm_srcdfduguk3l2aa, 119, 18);
                            gm_b16_8 t766 = GM_LD(gm_b16_8, (((uint8_t *)t763) + (uintptr_t)t765 * 88));
                            gm_l83 = t766;
                            gm_l84 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t768 = gm_l84;
                                    uint64_t t769 = GM_LD(uint64_t, (((uint8_t *)&gm_l83) + 8));
                                    uint8_t t770 = (t768 < t769);
                                    if (!t770) {
                                        goto gm_lb97;
                                    }
                                    {
                                        void * t771 = GM_LD(void *, ((uint8_t *)&gm_l83));
                                        uint64_t t772 = GM_LD(uint64_t, (((uint8_t *)&gm_l83) + 8));
                                        uint64_t t773 = gm_l84;
                                        {
                                            {
                                                uint32_t t774 = GM_LD(uint32_t, (((uint8_t *)t771) + (uintptr_t)t773 * 4));
                                                gm_l85 = t774;
                                                void * t775 = gm_l0;
                                                void * t776 = GM_LD(void *, (((uint8_t *)t775) + 8));
                                                uint64_t t777 = GM_LD(uint64_t, ((((uint8_t *)t775) + 8) + 8));
                                                uint32_t t778 = gm_l85;
                                                if ((uintptr_t)t778 >= (uintptr_t)(t777)) gm_trap_index((uintptr_t)t778, t777, gm_srcdfduguk3l2aa, 120, 19);
                                                void * t779 = (void *)(((uint8_t *)t776) + (uintptr_t)t778 * 40);
                                                gm_l86 = t779;
                                                void * t780 = gm_l86;
                                                gm_closure t781 = gm_l79;
                                                void * t782 = gm_l86;
                                                uint32_t t783 = GM_LD(uint32_t, (((uint8_t *)t782) + 8));
                                                gm_closure t784 = t781;
                                                gm_node *ccx785 = t784.cx;
                                                void * t786 = t784.code;
                                                uint32_t t787;
                                                if (GM_PTR_TAGGED(t786)) {
                                                    t787 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t786))(t783);
                                                } else {
                                                    t787 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t786)(t784.env, ccx785, NULL, t783);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll767;
                                                }
                                                GM_ST(uint32_t, (((uint8_t *)t780) + 8), t787);
                                                void * t788 = gm_l86;
                                                gm_closure t789 = gm_l79;
                                                void * t790 = gm_l86;
                                                uint32_t t791 = GM_LD(uint32_t, (((uint8_t *)t790) + 12));
                                                gm_closure t792 = t789;
                                                gm_node *ccx793 = t792.cx;
                                                void * t794 = t792.code;
                                                uint32_t t795;
                                                if (GM_PTR_TAGGED(t794)) {
                                                    t795 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t794))(t791);
                                                } else {
                                                    t795 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t794)(t792.env, ccx793, NULL, t791);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll767;
                                                }
                                                GM_ST(uint32_t, (((uint8_t *)t788) + 12), t795);
                                                void * t796 = gm_l86;
                                                gm_t9qkh0rsooc8d t797 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t796));
                                                uint8_t t798 = GM_LD(uint8_t, (((uint8_t *)&t797) + 0));
                                                uint8_t t799 = (uint8_t)(!(t798 == ((uint8_t)77ULL)));
                                                gm_t9qkh0rsooc8d t800;
                                                GM_ST(uint8_t, ((uint8_t *)&t800 + 0), ((uint8_t)77ULL));
                                                if (t799) {
                                                    void * t801 = gm_l86;
                                                    gm_closure t802 = gm_l79;
                                                    void * t803 = gm_l86;
                                                    uint32_t t804 = GM_LD(uint32_t, (((uint8_t *)t803) + 16));
                                                    gm_closure t805 = t802;
                                                    gm_node *ccx806 = t805.cx;
                                                    void * t807 = t805.code;
                                                    uint32_t t808;
                                                    if (GM_PTR_TAGGED(t807)) {
                                                        t808 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t807))(t804);
                                                    } else {
                                                        t808 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t807)(t805.env, ccx806, NULL, t804);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll767;
                                                    }
                                                    GM_ST(uint32_t, (((uint8_t *)t801) + 16), t808);
                                                }
                                                void * t809 = gm_l86;
                                                gm_t9qkh0rsooc8d t810 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t809));
                                                uint8_t t811 = gm_f_has_args_f3uehb5(t810);
                                                uint8_t t812 = (uint8_t)!t811;
                                                if (t812) {
                                                    goto gm_lb99;
                                                }
                                                gm_l88 = ((uint32_t)0ULL);
                                                void * t813 = gm_l86;
                                                uint32_t t814 = GM_LD(uint32_t, (((uint8_t *)t813) + 24));
                                                gm_l87 = t814;
                                                {
                                                    for (;;) {
                                                        uint32_t t816 = gm_l88;
                                                        uint32_t t817 = gm_l87;
                                                        uint8_t t818 = (t816 < t817);
                                                        if (!t818) {
                                                            goto gm_lb102;
                                                        }
                                                        {
                                                            {
                                                                {
                                                                    uint32_t t819 = gm_l88;
                                                                    gm_l89 = t819;
                                                                    {
                                                                        {
                                                                            uint32_t t820 = gm_l82;
                                                                            uint32_t t821 = gm_l33;
                                                                            uint8_t t822 = ((t820 == t821));
                                                                            if (!t822) {
                                                                                goto gm_lb108;
                                                                            }
                                                                            uint32_t t823 = gm_l89;
                                                                            uint8_t t824 = ((t823 == ((uint32_t)0ULL)));
                                                                            if (!t824) {
                                                                                goto gm_lb108;
                                                                            }
                                                                            void * t825 = gm_l86;
                                                                            gm_t9qkh0rsooc8d t826 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t825));
                                                                            uint8_t t827 = GM_LD(uint8_t, (((uint8_t *)&t826) + 0));
                                                                            uint8_t t828 = (uint8_t)((t827 == ((uint8_t)7ULL)));
                                                                            if (!t828) {
                                                                                goto gm_lb108;
                                                                            }
                                                                            goto gm_lb104;
                                                                        }
gm_lb108:;
                                                                    }
gm_lb107:;
                                                                    void * t829 = gm_l0;
                                                                    void * t830 = GM_LD(void *, (((uint8_t *)t829) + 48));
                                                                    uint64_t t831 = GM_LD(uint64_t, ((((uint8_t *)t829) + 48) + 8));
                                                                    void * t832 = gm_l86;
                                                                    uint32_t t833 = GM_LD(uint32_t, (((uint8_t *)t832) + 20));
                                                                    uint32_t t834 = gm_l89;
                                                                    uint32_t r835; bool o836 = __builtin_add_overflow(t833, t834, &r835);
                                                                    if (o836) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 128, 24);
                                                                    uint32_t t837 = r835;
                                                                    if ((uintptr_t)t837 >= (uintptr_t)(t831)) gm_trap_index((uintptr_t)t837, t831, gm_srcdfduguk3l2aa, 128, 17);
                                                                    gm_closure t838 = gm_l79;
                                                                    void * t839 = gm_l0;
                                                                    void * t840 = GM_LD(void *, (((uint8_t *)t839) + 48));
                                                                    uint64_t t841 = GM_LD(uint64_t, ((((uint8_t *)t839) + 48) + 8));
                                                                    void * t842 = gm_l86;
                                                                    uint32_t t843 = GM_LD(uint32_t, (((uint8_t *)t842) + 20));
                                                                    uint32_t t844 = gm_l89;
                                                                    uint32_t r845; bool o846 = __builtin_add_overflow(t843, t844, &r845);
                                                                    if (o846) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 128, 46);
                                                                    uint32_t t847 = r845;
                                                                    if ((uintptr_t)t847 >= (uintptr_t)(t841)) gm_trap_index((uintptr_t)t847, t841, gm_srcdfduguk3l2aa, 128, 39);
                                                                    uint32_t t848 = GM_LD(uint32_t, (((uint8_t *)t840) + (uintptr_t)t847 * 4));
                                                                    gm_closure t849 = t838;
                                                                    gm_node *ccx850 = t849.cx;
                                                                    void * t851 = t849.code;
                                                                    uint32_t t852;
                                                                    if (GM_PTR_TAGGED(t851)) {
                                                                        t852 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t851))(t848);
                                                                    } else {
                                                                        t852 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t851)(t849.env, ccx850, NULL, t848);
                                                                    }
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll815;
                                                                    }
                                                                    GM_ST(uint32_t, (((uint8_t *)t830) + (uintptr_t)t837 * 4), t852);
                                                                    goto gm_lb105;
                                                                }
gm_lb106:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 125, 13);
                                                            }
gm_lb105:;
                                                        }
gm_lb104:;
                                                        uint32_t t853 = gm_l88;
                                                        uint32_t t854 = (uint32_t)((uint32_t)t853 + (uint32_t)((uint32_t)1ULL));
                                                        gm_l88 = t854;
                                                    }
                                                }
                                                goto gm_ls855;
gm_ll815:;
                                                if (gm_unw.frame == &F.h && gm_unw.label == 19) {
                                                if (gm_unw.kind == GM_BREAK) {
                                                gm_unw.kind = GM_NONE; goto gm_lb102; }
                                                if (gm_unw.kind == GM_CONTINUE) {
                                                gm_unw.kind = GM_NONE; goto gm_lb104; }
                                                }
                                                goto gm_ll767;
gm_ls855:;
gm_lb102:;
                                                goto gm_lb100;
                                            }
gm_lb101:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 119, 9);
                                        }
gm_lb100:;
                                    }
gm_lb99:;
                                    uint64_t t856 = gm_l84;
                                    uint64_t t857 = (uint64_t)((uint64_t)t856 + (uint64_t)((uint64_t)1ULL));
                                    gm_l84 = t857;
                                }
                            }
                            goto gm_ls858;
gm_ll767:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 18) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb97; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb99; }
                            }
                            goto gm_ll754;
gm_ls858:;
gm_lb97:;
                            goto gm_lb95;
                        }
gm_lb96:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 118, 5);
                    }
gm_lb95:;
                }
gm_lb94:;
                uint64_t t859 = gm_l81;
                uint64_t t860 = (uint64_t)((uint64_t)t859 + (uint64_t)((uint64_t)1ULL));
                gm_l81 = t860;
            }
        }
        goto gm_ls861;
gm_ll754:;
        if (gm_unw.frame == &F.h && gm_unw.label == 17) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb92; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb94; }
        }
        goto gm_lad;
gm_ls861:;
gm_lb92:;
    }
    {
        void * t862 = gm_l0;
        gm_b0_1 t863 = gm_f_update_preds_3o2akde((void *)NULL, cx, NULL, t862);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)1);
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
__attribute__((aligned(4))) uint8_t gm_f_loop_tail_calls_vtgmj1v_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_loop_tail_calls_vtgmj1v F;
    void * gm_l0; /* f */
    uint8_t gm_l1; /* calls */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* b */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* v */
    void * gm_l8; /* i */
    uint32_t gm_l9; /* start */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint32_t gm_l12; /* b */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint32_t gm_l15; /* v */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* b */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint32_t gm_l22; /* v */
    uint32_t gm_l24; /* sum */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint32_t gm_l27; /* b */
    gm_thpdbp3q7rdrc gm_l28; /* t */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint32_t gm_l31; /* b */
    void * gm_l32; /* r */
    uint32_t gm_l33; /* head */
    gm_b16_8 gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint32_t gm_l38; /* v */
    uint32_t gm_l39; /* n */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint32_t gm_l44; /* v */
    uint32_t gm_l46; /* at */
    gm_b16_8 gm_l47; /* <tmp> */
    uint64_t gm_l48; /* <tmp> */
    gm_thpdbp3q7rdrc gm_l49; /* t */
    uint32_t gm_l50; /* p */
    uint32_t gm_l51; /* first */
    uint32_t gm_l52; /* so_far */
    uint32_t gm_l53; /* at */
    gm_b16_8 gm_l54; /* <tmp> */
    uint64_t gm_l55; /* <tmp> */
    gm_b16_8 gm_l56; /* <tmp> */
    uint64_t gm_l57; /* <tmp> */
    uint32_t gm_l58; /* b */
    uint64_t gm_l59; /* <tmp> */
    uint64_t gm_l60; /* <tmp> */
    uint64_t gm_l61; /* k */
    gm_b16_8 gm_l62; /* <tmp> */
    uint64_t gm_l63; /* <tmp> */
    gm_thpdbp3q7rdrc gm_l64; /* t */
    gm_b16_8 gm_l65; /* <tmp> */
    uint64_t gm_l66; /* <tmp> */
    uint32_t gm_l67; /* b */
    void * gm_l68; /* r */
    uint32_t gm_l69; /* v */
    uint32_t gm_l70; /* jump */
    uint32_t gm_l71; /* all */
    gm_b16_8 gm_l72; /* <tmp> */
    uint64_t gm_l73; /* <tmp> */
    uint64_t gm_l74; /* k */
    gm_thpdbp3q7rdrc gm_l75; /* t */
    void * gm_l76; /* xs */
    uint32_t gm_l77; /* next */
    gm_closure gm_l79; /* now */
    gm_b16_8 gm_l80; /* <tmp> */
    uint64_t gm_l81; /* <tmp> */
    uint32_t gm_l82; /* b */
    gm_b16_8 gm_l83; /* <tmp> */
    uint64_t gm_l84; /* <tmp> */
    uint32_t gm_l85; /* v */
    void * gm_l86; /* i */
    uint32_t gm_l87; /* <tmp> */
    uint32_t gm_l88; /* <tmp> */
    uint32_t gm_l89; /* k */
    GM_STACK_CHECK(&F, 5618u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l90;
    uint8_t gm_l91;
    gm_trphdlptjo4b3 gm_l92;
    uint8_t gm_l93;
    uint8_t gm_l94;
    gm_t9805qtonbsag gm_l95;
    gm_t1uu63rb5qtc2 gm_l96;
    int64_t gm_l97;
    {
        gm_l1 = ((uint8_t)0);
        void * t110 = gm_l0;
        gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)t110) + 128));
        gm_l2 = t111;
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t113 = gm_l3;
                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t115 = (t113 < t114);
                if (!t115) {
                    goto gm_lb1;
                }
                {
                    void * t116 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t118 = gm_l3;
                    {
                        {
                            uint32_t t119 = GM_LD(uint32_t, (((uint8_t *)t116) + (uintptr_t)t118 * 4));
                            gm_l4 = t119;
                            void * t120 = gm_l0;
                            void * t121 = GM_LD(void *, (((uint8_t *)t120) + 88));
                            uint64_t t122 = GM_LD(uint64_t, ((((uint8_t *)t120) + 88) + 8));
                            uint32_t t123 = gm_l4;
                            if ((uintptr_t)t123 >= (uintptr_t)(t122)) gm_trap_index((uintptr_t)t123, t122, gm_srcdfduguk3l2aa, 18, 18);
                            gm_b16_8 t124 = GM_LD(gm_b16_8, (((uint8_t *)t121) + (uintptr_t)t123 * 88));
                            gm_l5 = t124;
                            gm_l6 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t126 = gm_l6;
                                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint8_t t128 = (t126 < t127);
                                    if (!t128) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t129 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                        uint64_t t131 = gm_l6;
                                        {
                                            {
                                                uint32_t t132 = GM_LD(uint32_t, (((uint8_t *)t129) + (uintptr_t)t131 * 4));
                                                gm_l7 = t132;
                                                void * t133 = gm_l0;
                                                void * t134 = GM_LD(void *, (((uint8_t *)t133) + 8));
                                                uint64_t t135 = GM_LD(uint64_t, ((((uint8_t *)t133) + 8) + 8));
                                                uint32_t t136 = gm_l7;
                                                if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_srcdfduguk3l2aa, 19, 19);
                                                void * t137 = (void *)(((uint8_t *)t134) + (uintptr_t)t136 * 40);
                                                gm_l8 = t137;
                                                {
                                                    {
                                                        void * t138 = gm_l8;
                                                        gm_t9qkh0rsooc8d t139 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t138));
                                                        uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&t139) + 0));
                                                        uint8_t t141 = (uint8_t)((t140 == ((uint8_t)65ULL)));
                                                        if (!t141) {
                                                            goto gm_lb12;
                                                        }
                                                        void * t142 = gm_l8;
                                                        uint32_t t143 = GM_LD(uint32_t, (((uint8_t *)t142) + 8));
                                                        uint8_t t144 = ((t143 == ((uint32_t)4294967295ULL)));
                                                        if (!t144) {
                                                            goto gm_lb12;
                                                        }
                                                        void * t145 = gm_l8;
                                                        int64_t t146 = GM_LD(int64_t, (((uint8_t *)t145) + 32));
                                                        void * t147 = gm_l0;
                                                        uint32_t t148 = GM_LD(uint32_t, ((uint8_t *)t147));
                                                        int64_t t149 = (int64_t)t148;
                                                        uint8_t t150 = ((t146 == t149));
                                                        if (!t150) {
                                                            goto gm_lb12;
                                                        }
                                                        gm_t9qkh0rsooc8d t151;
                                                        GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)65ULL));
                                                        gm_l1 = ((uint8_t)1);
                                                        goto gm_lb11;
                                                    }
gm_lb12:;
                                                }
gm_lb11:;
                                                void * t152 = gm_l8;
                                                gm_t9qkh0rsooc8d t153 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t152));
                                                uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&t153) + 0));
                                                uint8_t t155 = (uint8_t)((t154 == ((uint8_t)3ULL)));
                                                gm_t9qkh0rsooc8d t156;
                                                GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)3ULL));
                                                if (t155) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 18, 9);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t157 = gm_l6;
                                    uint64_t t158 = (uint64_t)((uint64_t)t157 + (uint64_t)((uint64_t)1ULL));
                                    gm_l6 = t158;
                                }
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 17, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t159 = gm_l3;
                uint64_t t160 = (uint64_t)((uint64_t)t159 + (uint64_t)((uint64_t)1ULL));
                gm_l3 = t160;
            }
        }
gm_lb1:;
    }
    {
        uint8_t t161 = gm_l1;
        uint8_t t162 = (uint8_t)!t161;
        if (t162) {
            gm_l91 = ((uint8_t)1);
        } else {
            void * t163 = gm_l0;
            uint64_t t164 = GM_LD(uint64_t, ((((uint8_t *)t163) + 288) + 8));
            uint8_t t165 = (t164 > ((uint64_t)0ULL));
            gm_l91 = t165;
        }
        uint8_t t166 = gm_l91;
        if (t166) {
            gm_l90 = ((uint8_t)1);
        } else {
            void * t167 = gm_l0;
            uint32_t t168 = GM_LD(uint32_t, (((uint8_t *)t167) + 408));
            uint8_t t169 = (!(t168 == ((uint32_t)4294967295ULL)));
            gm_l90 = t169;
        }
        uint8_t t170 = gm_l90;
        if (t170) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t171 = gm_l0;
        void * t172 = GM_LD(void *, (((uint8_t *)t171) + 128));
        uint64_t t173 = GM_LD(uint64_t, ((((uint8_t *)t171) + 128) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t173)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t173, gm_srcdfduguk3l2aa, 26, 14);
        uint32_t t174 = GM_LD(uint32_t, (((uint8_t *)t172) + (uintptr_t)((uint64_t)0ULL) * 4));
        gm_l9 = t174;
        void * t175 = gm_l0;
        void * t176 = GM_LD(void *, (((uint8_t *)t175) + 88));
        uint64_t t177 = GM_LD(uint64_t, ((((uint8_t *)t175) + 88) + 8));
        uint32_t t178 = gm_l9;
        if ((uintptr_t)t178 >= (uintptr_t)(t177)) gm_trap_index((uintptr_t)t178, t177, gm_srcdfduguk3l2aa, 27, 8);
        uint64_t t179 = GM_LD(uint64_t, (((((uint8_t *)t176) + (uintptr_t)t178 * 88) + 40) + 8));
        uint8_t t180 = (t179 > ((uint64_t)0ULL));
        if (t180) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t181 = gm_l0;
        gm_b16_8 t182 = GM_LD(gm_b16_8, (((uint8_t *)t181) + 128));
        gm_l10 = t182;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t184 = gm_l11;
                uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t186 = (t184 < t185);
                if (!t186) {
                    goto gm_lb13;
                }
                {
                    void * t187 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t189 = gm_l11;
                    {
                        {
                            uint32_t t190 = GM_LD(uint32_t, (((uint8_t *)t187) + (uintptr_t)t189 * 4));
                            gm_l12 = t190;
                            uint32_t t191 = gm_l12;
                            uint32_t t192 = gm_l9;
                            uint8_t t193 = (!(t191 == t192));
                            if (t193) {
                                void * t194 = gm_l0;
                                void * t195 = GM_LD(void *, (((uint8_t *)t194) + 88));
                                uint64_t t196 = GM_LD(uint64_t, ((((uint8_t *)t194) + 88) + 8));
                                uint32_t t197 = gm_l12;
                                if ((uintptr_t)t197 >= (uintptr_t)(t196)) gm_trap_index((uintptr_t)t197, t196, gm_srcdfduguk3l2aa, 28, 53);
                                gm_b16_8 t198 = GM_LD(gm_b16_8, (((uint8_t *)t195) + (uintptr_t)t197 * 88));
                                gm_l13 = t198;
                                gm_l14 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t200 = gm_l14;
                                        uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                        uint8_t t202 = (t200 < t201);
                                        if (!t202) {
                                            goto gm_lb18;
                                        }
                                        {
                                            void * t203 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                            uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                            uint64_t t205 = gm_l14;
                                            {
                                                {
                                                    uint32_t t206 = GM_LD(uint32_t, (((uint8_t *)t203) + (uintptr_t)t205 * 4));
                                                    gm_l15 = t206;
                                                    void * t207 = gm_l0;
                                                    void * t208 = GM_LD(void *, (((uint8_t *)t207) + 8));
                                                    uint64_t t209 = GM_LD(uint64_t, ((((uint8_t *)t207) + 8) + 8));
                                                    uint32_t t210 = gm_l15;
                                                    if ((uintptr_t)t210 >= (uintptr_t)(t209)) gm_trap_index((uintptr_t)t210, t209, gm_srcdfduguk3l2aa, 28, 74);
                                                    gm_t9qkh0rsooc8d t211 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t208) + (uintptr_t)t210 * 40));
                                                    uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&t211) + 0));
                                                    uint8_t t213 = (uint8_t)((t212 == ((uint8_t)6ULL)));
                                                    gm_t9qkh0rsooc8d t214;
                                                    GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)6ULL));
                                                    if (t213) {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    goto gm_lb21;
                                                }
gm_lb22:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 28, 44);
                                            }
gm_lb21:;
                                        }
gm_lb20:;
                                        uint64_t t215 = gm_l14;
                                        uint64_t t216 = (uint64_t)((uint64_t)t215 + (uint64_t)((uint64_t)1ULL));
                                        gm_l14 = t216;
                                    }
                                }
gm_lb18:;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 28, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t217 = gm_l11;
                uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t218;
            }
        }
gm_lb13:;
    }
    {
        void * t219 = gm_l0;
        uint64_t t220 = GM_LD(uint64_t, ((((uint8_t *)t219) + 8) + 8));
        gm_b16_8 t221 = gm_f_make_fill_bqbf5rp_s8bq5vr((void *)NULL, cx, NULL, t220, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kltovid0hhm)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t221;
        void * t222 = gm_l0;
        gm_b16_8 t223 = GM_LD(gm_b16_8, (((uint8_t *)t222) + 128));
        gm_l17 = t223;
        gm_l18 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t225 = gm_l18;
                uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint8_t t227 = (t225 < t226);
                if (!t227) {
                    goto gm_lb23;
                }
                {
                    void * t228 = GM_LD(void *, ((uint8_t *)&gm_l17));
                    uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint64_t t230 = gm_l18;
                    {
                        {
                            uint32_t t231 = GM_LD(uint32_t, (((uint8_t *)t228) + (uintptr_t)t230 * 4));
                            gm_l19 = t231;
                            void * t232 = gm_l0;
                            void * t233 = GM_LD(void *, (((uint8_t *)t232) + 88));
                            uint64_t t234 = GM_LD(uint64_t, ((((uint8_t *)t232) + 88) + 8));
                            uint32_t t235 = gm_l19;
                            if ((uintptr_t)t235 >= (uintptr_t)(t234)) gm_trap_index((uintptr_t)t235, t234, gm_srcdfduguk3l2aa, 30, 33);
                            gm_b16_8 t236 = GM_LD(gm_b16_8, (((uint8_t *)t233) + (uintptr_t)t235 * 88));
                            gm_l20 = t236;
                            gm_l21 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t238 = gm_l21;
                                    uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                    uint8_t t240 = (t238 < t239);
                                    if (!t240) {
                                        goto gm_lb28;
                                    }
                                    {
                                        void * t241 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                        uint64_t t242 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                        uint64_t t243 = gm_l21;
                                        {
                                            {
                                                uint32_t t244 = GM_LD(uint32_t, (((uint8_t *)t241) + (uintptr_t)t243 * 4));
                                                gm_l22 = t244;
                                                void * t245 = gm_l0;
                                                void * t246 = gm_l0;
                                                void * t247 = GM_LD(void *, (((uint8_t *)t246) + 8));
                                                uint64_t t248 = GM_LD(uint64_t, ((((uint8_t *)t246) + 8) + 8));
                                                uint32_t t249 = gm_l22;
                                                if ((uintptr_t)t249 >= (uintptr_t)(t248)) gm_trap_index((uintptr_t)t249, t248, gm_srcdfduguk3l2aa, 30, 72);
                                                void * t250 = (void *)(((uint8_t *)t247) + (uintptr_t)t249 * 40);
                                                gm_closure t251 = ((gm_closure){(void *)gm_f_fn_rhp5cfk, (void *)&F.h, cx});
                                                gm_f_for_each_operand_or5iqkt(t245, t250, t251);
                                                if (gm_unw.kind) {
                                                    goto gm_ll237;
                                                }
                                                goto gm_lb31;
                                            }
gm_lb32:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 30, 24);
                                        }
gm_lb31:;
                                    }
gm_lb30:;
                                    uint64_t t252 = gm_l21;
                                    uint64_t t253 = (uint64_t)((uint64_t)t252 + (uint64_t)((uint64_t)1ULL));
                                    gm_l21 = t253;
                                }
                            }
                            goto gm_ls254;
gm_ll237:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb28; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb30; }
                            }
                            goto gm_ll224;
gm_ls254:;
gm_lb28:;
                            goto gm_lb26;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 30, 5);
                    }
gm_lb26:;
                }
gm_lb25:;
                uint64_t t255 = gm_l18;
                uint64_t t256 = (uint64_t)((uint64_t)t255 + (uint64_t)((uint64_t)1ULL));
                gm_l18 = t256;
            }
        }
        goto gm_ls257;
gm_ll224:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb23; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb25; }
        }
        goto gm_lad;
gm_ls257:;
gm_lb23:;
    }
    {
        gm_trqfvmjtt4sij t258;
        gm_f_list_pvg93sg_s8bq5vr((void *)&t258, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l23 = t258;
        gm_l24 = ((uint32_t)4294967295ULL);
        void * t259 = gm_l0;
        gm_b16_8 t260 = GM_LD(gm_b16_8, (((uint8_t *)t259) + 128));
        gm_l25 = t260;
        gm_l26 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t262 = gm_l26;
                uint64_t t263 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                uint8_t t264 = (t262 < t263);
                if (!t264) {
                    goto gm_lb33;
                }
                {
                    void * t265 = GM_LD(void *, ((uint8_t *)&gm_l25));
                    uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    uint64_t t267 = gm_l26;
                    {
                        {
                            uint32_t t268 = GM_LD(uint32_t, (((uint8_t *)t265) + (uintptr_t)t267 * 4));
                            gm_l27 = t268;
                            void * t269 = gm_l0;
                            uint32_t t270 = gm_l27;
                            gm_b16_8 t271 = F.l16;
                            gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&t271));
                            gm_f_tail_of_laf379o((void *)&gm_l92, t269, t270, t272);
                            uint8_t t273 = (uint8_t)((((uint8_t *)&gm_l92))[16] != 0);
                            if (t273) {
                                gm_thpdbp3q7rdrc t274 = GM_LD(gm_thpdbp3q7rdrc, ((uint8_t *)&gm_l92));
                                gm_l28 = t274;
                            } else {
                                goto gm_lb35;
                            }
                            uint32_t t275 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                            uint8_t t276 = (!(t275 == ((uint32_t)4294967295ULL)));
                            if (t276) {
                                {
                                    {
                                        uint32_t t277 = gm_l24;
                                        uint8_t t278 = (!(t277 == ((uint32_t)4294967295ULL)));
                                        if (!t278) {
                                            goto gm_lb39;
                                        }
                                        void * t279 = gm_l0;
                                        void * t280 = GM_LD(void *, (((uint8_t *)t279) + 8));
                                        uint64_t t281 = GM_LD(uint64_t, ((((uint8_t *)t279) + 8) + 8));
                                        uint32_t t282 = gm_l24;
                                        if ((uintptr_t)t282 >= (uintptr_t)(t281)) gm_trap_index((uintptr_t)t282, t281, gm_srcdfduguk3l2aa, 36, 36);
                                        gm_t9qkh0rsooc8d t283 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t280) + (uintptr_t)t282 * 40));
                                        void * t284 = gm_l0;
                                        void * t285 = GM_LD(void *, (((uint8_t *)t284) + 8));
                                        uint64_t t286 = GM_LD(uint64_t, ((((uint8_t *)t284) + 8) + 8));
                                        uint32_t t287 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                                        if ((uintptr_t)t287 >= (uintptr_t)(t286)) gm_trap_index((uintptr_t)t287, t286, gm_srcdfduguk3l2aa, 36, 57);
                                        gm_t9qkh0rsooc8d t288 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t285) + (uintptr_t)t287 * 40));
                                        uint8_t t289 = (!gm_eqskds3peaki(((uint8_t *)&t283), ((uint8_t *)&t288)));
                                        if (!t289) {
                                            goto gm_lb39;
                                        }
                                        goto gm_lb35;
                                    }
gm_lb39:;
                                }
gm_lb38:;
                                uint32_t t290 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                                gm_l24 = t290;
                            }
                            void * t291 = (void *)((uint8_t *)&F.l23);
                            gm_thpdbp3q7rdrc t292 = gm_l28;
                            gm_b0_1 t293 = gm_f_push_peh94vo_s8bq5vr((void *)NULL, cx, NULL, t291, t292);
                            if (gm_unw.kind) {
                                goto gm_ll261;
                            }
                            goto gm_lb36;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 33, 5);
                    }
gm_lb36:;
                }
gm_lb35:;
                uint64_t t294 = gm_l26;
                uint64_t t295 = (uint64_t)((uint64_t)t294 + (uint64_t)((uint64_t)1ULL));
                gm_l26 = t295;
            }
        }
        goto gm_ls296;
gm_ll261:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb33; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb35; }
        }
        goto gm_lad;
gm_ls296:;
gm_lb33:;
    }
    {
        uint64_t t297 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
        uint8_t t298 = ((t297 == ((uint64_t)0ULL)));
        if (t298) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        uint32_t t299 = gm_l24;
        uint8_t t300 = (!(t299 == ((uint32_t)4294967295ULL)));
        if (t300) {
            void * t301 = gm_l0;
            gm_b16_8 t302 = GM_LD(gm_b16_8, (((uint8_t *)t301) + 128));
            gm_l29 = t302;
            gm_l30 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t304 = gm_l30;
                    uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                    uint8_t t306 = (t304 < t305);
                    if (!t306) {
                        goto gm_lb40;
                    }
                    {
                        void * t307 = GM_LD(void *, ((uint8_t *)&gm_l29));
                        uint64_t t308 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                        uint64_t t309 = gm_l30;
                        {
                            {
                                uint32_t t310 = GM_LD(uint32_t, (((uint8_t *)t307) + (uintptr_t)t309 * 4));
                                gm_l31 = t310;
                                void * t311 = gm_l0;
                                uint32_t t312 = gm_l31;
                                void * t313 = gm_f_terminator_vfgmu2g(t311, t312);
                                gm_l32 = t313;
                                {
                                    {
                                        void * t314 = gm_l32;
                                        gm_t9qkh0rsooc8d t315 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t314));
                                        uint8_t t316 = GM_LD(uint8_t, (((uint8_t *)&t315) + 0));
                                        uint8_t t317 = (uint8_t)((t316 == ((uint8_t)78ULL)));
                                        if (!t317) {
                                            goto gm_lb46;
                                        }
                                        void * t318 = gm_l32;
                                        uint32_t t319 = GM_LD(uint32_t, (((uint8_t *)t318) + 8));
                                        uint8_t t320 = ((t319 == ((uint32_t)4294967295ULL)));
                                        gm_t9qkh0rsooc8d t321;
                                        GM_ST(uint8_t, ((uint8_t *)&t321 + 0), ((uint8_t)78ULL));
                                        if (t320) {
                                            gm_l94 = ((uint8_t)1);
                                        } else {
                                            void * t322 = gm_l32;
                                            uint32_t t323 = GM_LD(uint32_t, (((uint8_t *)t322) + 12));
                                            uint8_t t324 = (!(t323 == ((uint32_t)4294967295ULL)));
                                            gm_l94 = t324;
                                        }
                                        uint8_t t325 = gm_l94;
                                        if (t325) {
                                            gm_l93 = ((uint8_t)1);
                                        } else {
                                            void * t326 = gm_l32;
                                            gm_t9qkh0rsooc8d t327 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t326) + 1));
                                            uint8_t t328 = GM_LD(uint8_t, (((uint8_t *)&t327) + 0));
                                            uint8_t t329 = (uint8_t)(!(t328 == ((uint8_t)7ULL)));
                                            gm_t9qkh0rsooc8d t330;
                                            GM_ST(uint8_t, ((uint8_t *)&t330 + 0), ((uint8_t)7ULL));
                                            gm_l93 = t329;
                                        }
                                        uint8_t t331 = gm_l93;
                                        if (!t331) {
                                            goto gm_lb46;
                                        }
                                        F.ret = ((uint8_t)0);
                                        goto gm_fret;
                                    }
gm_lb46:;
                                }
gm_lb45:;
                                goto gm_lb43;
                            }
gm_lb44:;
                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 44, 9);
                        }
gm_lb43:;
                    }
gm_lb42:;
                    uint64_t t332 = gm_l30;
                    uint64_t t333 = (uint64_t)((uint64_t)t332 + (uint64_t)((uint64_t)1ULL));
                    gm_l30 = t333;
                }
            }
gm_lb40:;
        }
        void * t334 = gm_l0;
        uint32_t t335 = gm_f_new_block_9e7d5je_s8bq5vr((void *)NULL, cx, NULL, t334);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l33 = t335;
    }
    {
        void * t336 = gm_l0;
        void * t337 = (void *)(((uint8_t *)t336) + 128);
        uint32_t t338 = gm_l33;
        gm_b0_1 t339 = gm_f_insert_d2f3mei_s8bq5vr((void *)NULL, cx, NULL, t337, ((uint64_t)1ULL), t338);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t340 = gm_l0;
        void * t341 = GM_LD(void *, (((uint8_t *)t340) + 88));
        uint64_t t342 = GM_LD(uint64_t, ((((uint8_t *)t340) + 88) + 8));
        uint32_t t343 = gm_l33;
        if ((uintptr_t)t343 >= (uintptr_t)(t342)) gm_trap_index((uintptr_t)t343, t342, gm_srcdfduguk3l2aa, 52, 5);
        void * t344 = gm_l0;
        void * t345 = GM_LD(void *, (((uint8_t *)t344) + 88));
        uint64_t t346 = GM_LD(uint64_t, ((((uint8_t *)t344) + 88) + 8));
        uint32_t t347 = gm_l9;
        if ((uintptr_t)t347 >= (uintptr_t)(t346)) gm_trap_index((uintptr_t)t347, t346, gm_srcdfduguk3l2aa, 52, 27);
        uint8_t t348 = GM_LD(uint8_t, ((((uint8_t *)t345) + (uintptr_t)t347 * 88) + 80));
        GM_ST(uint8_t, ((((uint8_t *)t341) + (uintptr_t)t343 * 88) + 80), t348);
        gm_trqfvmjtt4sij t349;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t349, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l34 = t349;
        gm_trqfvmjtt4sij t350;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t350, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l35 = t350;
        void * t351 = gm_l0;
        void * t352 = GM_LD(void *, (((uint8_t *)t351) + 88));
        uint64_t t353 = GM_LD(uint64_t, ((((uint8_t *)t351) + 88) + 8));
        uint32_t t354 = gm_l9;
        if ((uintptr_t)t354 >= (uintptr_t)(t353)) gm_trap_index((uintptr_t)t354, t353, gm_srcdfduguk3l2aa, 55, 14);
        gm_b16_8 t355 = GM_LD(gm_b16_8, (((uint8_t *)t352) + (uintptr_t)t354 * 88));
        gm_l36 = t355;
        gm_l37 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t357 = gm_l37;
                uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                uint8_t t359 = (t357 < t358);
                if (!t359) {
                    goto gm_lb47;
                }
                {
                    void * t360 = GM_LD(void *, ((uint8_t *)&gm_l36));
                    uint64_t t361 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                    uint64_t t362 = gm_l37;
                    {
                        {
                            uint32_t t363 = GM_LD(uint32_t, (((uint8_t *)t360) + (uintptr_t)t362 * 4));
                            gm_l38 = t363;
                            void * t364 = gm_l0;
                            void * t365 = GM_LD(void *, (((uint8_t *)t364) + 8));
                            uint64_t t366 = GM_LD(uint64_t, ((((uint8_t *)t364) + 8) + 8));
                            uint32_t t367 = gm_l38;
                            if ((uintptr_t)t367 >= (uintptr_t)(t366)) gm_trap_index((uintptr_t)t367, t366, gm_srcdfduguk3l2aa, 55, 39);
                            gm_t9qkh0rsooc8d t368 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t365) + (uintptr_t)t367 * 40));
                            uint8_t t369 = GM_LD(uint8_t, (((uint8_t *)&t368) + 0));
                            uint8_t t370 = (uint8_t)((t369 == ((uint8_t)6ULL)));
                            gm_t9qkh0rsooc8d t371;
                            GM_ST(uint8_t, ((uint8_t *)&t371 + 0), ((uint8_t)6ULL));
                            if (t370) {
                                void * t372 = (void *)((uint8_t *)&F.l34);
                                uint32_t t373 = gm_l38;
                                gm_b0_1 t374 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t372, t373);
                                if (gm_unw.kind) {
                                    goto gm_ll356;
                                }
                            } else {
                                void * t375 = (void *)((uint8_t *)&F.l35);
                                uint32_t t376 = gm_l38;
                                gm_b0_1 t377 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t375, t376);
                                if (gm_unw.kind) {
                                    goto gm_ll356;
                                }
                            }
                            goto gm_lb50;
                        }
gm_lb51:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 55, 5);
                    }
gm_lb50:;
                }
gm_lb49:;
                uint64_t t378 = gm_l37;
                uint64_t t379 = (uint64_t)((uint64_t)t378 + (uint64_t)((uint64_t)1ULL));
                gm_l37 = t379;
            }
        }
        goto gm_ls380;
gm_ll356:;
        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb47; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb49; }
        }
        goto gm_lad;
gm_ls380:;
gm_lb47:;
        uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
        uint64_t r382; bool o383 = __builtin_add_overflow(t381, ((uint64_t)1ULL), &r382);
        if (o383) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 56, 11);
        uint64_t t384 = r382;
        if (!((uint64_t)(t384) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcdfduguk3l2aa, 56, 10);
        uint32_t t385 = (uint32_t)t384;
        gm_l39 = t385;
    }
    {
        void * t386 = gm_l0;
        uint64_t t387 = GM_LD(uint64_t, ((((uint8_t *)t386) + 8) + 8));
        gm_b16_8 t388 = gm_f_make_fill_bqbf5rp_s8bq5vr((void *)NULL, cx, NULL, t387, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ko9lbnen6i8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l40 = t388;
        gm_trqfvmjtt4sij t389;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t389, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l41 = t389;
        gm_b16_8 t390 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
        gm_l42 = t390;
        gm_l43 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t392 = gm_l43;
                uint64_t t393 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                uint8_t t394 = (t392 < t393);
                if (!t394) {
                    goto gm_lb52;
                }
                {
                    void * t395 = GM_LD(void *, ((uint8_t *)&gm_l42));
                    uint64_t t396 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                    uint64_t t397 = gm_l43;
                    {
                        {
                            uint32_t t398 = GM_LD(uint32_t, (((uint8_t *)t395) + (uintptr_t)t397 * 4));
                            gm_l44 = t398;
                            {
                                void * t399 = gm_l0;
                                void * t400 = GM_LD(void *, (((uint8_t *)t399) + 8));
                                uint64_t t401 = GM_LD(uint64_t, ((((uint8_t *)t399) + 8) + 8));
                                uint32_t t402 = gm_l44;
                                if ((uintptr_t)t402 >= (uintptr_t)(t401)) gm_trap_index((uintptr_t)t402, t401, gm_srcdfduguk3l2aa, 60, 14);
                                memmove(((uint8_t *)&F.l45), (((uint8_t *)t400) + (uintptr_t)t402 * 40), 40);
                            }
                            void * t403 = gm_l0;
                            uint64_t t404 = GM_LD(uint64_t, ((((uint8_t *)t403) + 48) + 8));
                            if (!((uint64_t)(t404) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcdfduguk3l2aa, 61, 15);
                            uint32_t t405 = (uint32_t)t404;
                            gm_l46 = t405;
                            void * t406 = gm_l0;
                            void * t407 = (void *)(((uint8_t *)t406) + 48);
                            uint32_t t408 = gm_l44;
                            gm_b0_1 t409 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t407, t408);
                            if (gm_unw.kind) {
                                goto gm_ll391;
                            }
                            gm_b16_8 t410 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
                            gm_l47 = t410;
                            gm_l48 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t412 = gm_l48;
                                    uint64_t t413 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                    uint8_t t414 = (t412 < t413);
                                    if (!t414) {
                                        goto gm_lb57;
                                    }
                                    {
                                        void * t415 = GM_LD(void *, ((uint8_t *)&gm_l47));
                                        uint64_t t416 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                        uint64_t t417 = gm_l48;
                                        {
                                            {
                                                gm_thpdbp3q7rdrc t418 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)t415) + (uintptr_t)t417 * 16));
                                                gm_l49 = t418;
                                                void * t419 = gm_l0;
                                                void * t420 = (void *)(((uint8_t *)t419) + 48);
                                                void * t421 = gm_l0;
                                                void * t422 = GM_LD(void *, (((uint8_t *)t421) + 48));
                                                uint64_t t423 = GM_LD(uint64_t, ((((uint8_t *)t421) + 48) + 8));
                                                void * t424 = gm_l0;
                                                void * t425 = GM_LD(void *, (((uint8_t *)t424) + 8));
                                                uint64_t t426 = GM_LD(uint64_t, ((((uint8_t *)t424) + 8) + 8));
                                                uint32_t t427 = GM_LD(uint32_t, (((uint8_t *)&gm_l49) + 4));
                                                if ((uintptr_t)t427 >= (uintptr_t)(t426)) gm_trap_index((uintptr_t)t427, t426, gm_srcdfduguk3l2aa, 63, 45);
                                                uint32_t t428 = GM_LD(uint32_t, ((((uint8_t *)t425) + (uintptr_t)t427 * 40) + 20));
                                                uint32_t t429 = GM_LD(uint32_t, (((uint8_t *)&F.l45) + 20));
                                                uint32_t r430; bool o431 = __builtin_add_overflow(t428, t429, &r430);
                                                if (o431) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 63, 45);
                                                uint32_t t432 = r430;
                                                if ((uintptr_t)t432 >= (uintptr_t)(t423)) gm_trap_index((uintptr_t)t432, t423, gm_srcdfduguk3l2aa, 63, 38);
                                                uint32_t t433 = GM_LD(uint32_t, (((uint8_t *)t422) + (uintptr_t)t432 * 4));
                                                uint32_t t434 = (uint32_t)~((uint32_t)3758096384ULL);
                                                uint32_t t435 = (uint32_t)(t433 & t434);
                                                gm_b0_1 t436 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t420, t435);
                                                if (gm_unw.kind) {
                                                    goto gm_ll411;
                                                }
                                                goto gm_lb60;
                                            }
gm_lb61:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 63, 9);
                                        }
gm_lb60:;
                                    }
gm_lb59:;
                                    uint64_t t437 = gm_l48;
                                    uint64_t t438 = (uint64_t)((uint64_t)t437 + (uint64_t)((uint64_t)1ULL));
                                    gm_l48 = t438;
                                }
                            }
                            goto gm_ls439;
gm_ll411:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 10) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb57; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb59; }
                            }
                            goto gm_ll391;
gm_ls439:;
gm_lb57:;
                            {
                                void * t440 = gm_l0;
                                void * t441 = gm_l0;
                                uint32_t t442 = gm_l44;
                                gm_t9qkh0rsooc8d t443;
                                GM_ST(uint8_t, ((uint8_t *)&t443 + 0), ((uint8_t)7ULL));
                                gm_t9qkh0rsooc8d t444 = gm_f_phi_type_vjj049l(t441, t442);
                                gm_t9qkh0rsooc8d t445 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t446 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t447 = gm_l46;
                                uint32_t t448 = gm_l39;
                                gm_tv02ib90236ti t449;
                                GM_ST(uint8_t, (uint8_t *)&t449 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t449 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t449 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t449 + 0), t443);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t449 + 1), t444);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t449 + 2), t445);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t449 + 3), t446);
                                GM_ST(uint8_t, ((uint8_t *)&t449 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 20), t447);
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 24), t448);
                                GM_ST(int64_t, ((uint8_t *)&t449 + 32), ((int64_t)0LL));
                                uint32_t t450 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t440, &t449);
                                if (gm_unw.kind) {
                                    goto gm_ll391;
                                }
                                gm_l50 = t450;
                            }
                            void * t451 = GM_LD(void *, ((uint8_t *)&F.l40));
                            uint64_t t452 = GM_LD(uint64_t, (((uint8_t *)&F.l40) + 8));
                            uint32_t t453 = gm_l44;
                            if ((uintptr_t)t453 >= (uintptr_t)(t452)) gm_trap_index((uintptr_t)t453, t452, gm_srcdfduguk3l2aa, 65, 9);
                            uint32_t t454 = gm_l50;
                            GM_ST(uint32_t, (((uint8_t *)t451) + (uintptr_t)t453 * 4), t454);
                            void * t455 = (void *)((uint8_t *)&F.l41);
                            uint32_t t456 = gm_l50;
                            gm_b0_1 t457 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t455, t456);
                            if (gm_unw.kind) {
                                goto gm_ll391;
                            }
                            goto gm_lb55;
                        }
gm_lb56:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 59, 5);
                    }
gm_lb55:;
                }
gm_lb54:;
                uint64_t t458 = gm_l43;
                uint64_t t459 = (uint64_t)((uint64_t)t458 + (uint64_t)((uint64_t)1ULL));
                gm_l43 = t459;
            }
        }
        goto gm_ls460;
gm_ll391:;
        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb52; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb54; }
        }
        goto gm_lad;
gm_ls460:;
gm_lb52:;
    }
    {
        gm_l51 = ((uint32_t)4294967295ULL);
        gm_l52 = ((uint32_t)4294967295ULL);
        uint32_t t461 = gm_l24;
        uint8_t t462 = (!(t461 == ((uint32_t)4294967295ULL)));
        if (t462) {
            {
                void * t463 = gm_l0;
                gm_t9qkh0rsooc8d t464 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                gm_t9qkh0rsooc8d t465 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                gm_t9qkh0rsooc8d t466 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                void * t467 = gm_l0;
                void * t468 = GM_LD(void *, (((uint8_t *)t467) + 8));
                uint64_t t469 = GM_LD(uint64_t, ((((uint8_t *)t467) + 8) + 8));
                uint32_t t470 = gm_l24;
                if ((uintptr_t)t470 >= (uintptr_t)(t469)) gm_trap_index((uintptr_t)t470, t469, gm_srcdfduguk3l2aa, 71, 57);
                gm_t9qkh0rsooc8d t471 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t468) + (uintptr_t)t470 * 40));
                gm_t9qkh0rsooc8d t472;
                GM_ST(uint8_t, ((uint8_t *)&t472 + 0), ((uint8_t)1ULL));
                int64_t t473 = gm_f_neutral_ukilf7c(t471);
                gm_tv02ib90236ti t474;
                GM_ST(uint8_t, (uint8_t *)&t474 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t474 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t474 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t474 + 0), t472);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t474 + 1), t464);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t474 + 2), t465);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t474 + 3), t466);
                GM_ST(uint8_t, ((uint8_t *)&t474 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 8), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 12), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 20), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 24), ((uint32_t)0ULL));
                GM_ST(int64_t, ((uint8_t *)&t474 + 32), t473);
                uint32_t t475 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t463, &t474);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l51 = t475;
            }
            void * t476 = (void *)((uint8_t *)&F.l34);
            uint32_t t477 = gm_l51;
            gm_b0_1 t478 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t476, t477);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t479 = gm_l0;
            uint64_t t480 = GM_LD(uint64_t, ((((uint8_t *)t479) + 48) + 8));
            if (!((uint64_t)(t480) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcdfduguk3l2aa, 73, 15);
            uint32_t t481 = (uint32_t)t480;
            gm_l53 = t481;
            void * t482 = gm_l0;
            void * t483 = (void *)(((uint8_t *)t482) + 48);
            uint32_t t484 = gm_l51;
            gm_b0_1 t485 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t483, t484);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t486 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
            gm_l54 = t486;
            gm_l55 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t488 = gm_l55;
                    uint64_t t489 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                    uint8_t t490 = (t488 < t489);
                    if (!t490) {
                        goto gm_lb62;
                    }
                    {
                        void * t491 = GM_LD(void *, ((uint8_t *)&gm_l54));
                        uint64_t t492 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                        uint64_t t493 = gm_l55;
                        {
                            {
                                void * t494 = gm_l0;
                                void * t495 = (void *)(((uint8_t *)t494) + 48);
                                gm_b0_1 t496 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t495, ((uint32_t)4294967295ULL));
                                if (gm_unw.kind) {
                                    goto gm_ll487;
                                }
                                goto gm_lb65;
                            }
gm_lb66:;
                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 75, 9);
                        }
gm_lb65:;
                    }
gm_lb64:;
                    uint64_t t497 = gm_l55;
                    uint64_t t498 = (uint64_t)((uint64_t)t497 + (uint64_t)((uint64_t)1ULL));
                    gm_l55 = t498;
                }
            }
            goto gm_ls499;
gm_ll487:;
            if (gm_unw.frame == &F.h && gm_unw.label == 11) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb62; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb64; }
            }
            goto gm_lad;
gm_ls499:;
gm_lb62:;
            {
                void * t500 = gm_l0;
                gm_t9qkh0rsooc8d t501 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                gm_t9qkh0rsooc8d t502 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                gm_t9qkh0rsooc8d t503 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                uint32_t t504 = gm_l53;
                uint32_t t505 = gm_l39;
                gm_t9qkh0rsooc8d t506;
                GM_ST(uint8_t, ((uint8_t *)&t506 + 0), ((uint8_t)7ULL));
                gm_tv02ib90236ti t507;
                GM_ST(uint8_t, (uint8_t *)&t507 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t507 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t507 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t507 + 0), t506);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t507 + 1), t501);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t507 + 2), t502);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t507 + 3), t503);
                GM_ST(uint8_t, ((uint8_t *)&t507 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t507 + 8), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t507 + 12), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t507 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t507 + 20), t504);
                GM_ST(uint32_t, ((uint8_t *)&t507 + 24), t505);
                GM_ST(int64_t, ((uint8_t *)&t507 + 32), ((int64_t)0LL));
                uint32_t t508 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t500, &t507);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l52 = t508;
            }
            void * t509 = (void *)((uint8_t *)&F.l41);
            uint32_t t510 = gm_l52;
            gm_b0_1 t511 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t509, t510);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        void * t512 = (void *)((uint8_t *)&F.l34);
        void * t513 = gm_l0;
        gm_t9qkh0rsooc8d t514 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t515 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t516 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t517 = gm_l33;
        gm_t9qkh0rsooc8d t518;
        GM_ST(uint8_t, ((uint8_t *)&t518 + 0), ((uint8_t)72ULL));
        gm_tv02ib90236ti t519;
        GM_ST(uint8_t, (uint8_t *)&t519 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t519 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t519 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t519 + 0), t518);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t519 + 1), t514);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t519 + 2), t515);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t519 + 3), t516);
        GM_ST(uint8_t, ((uint8_t *)&t519 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t519 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t519 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t519 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t519 + 20), t517);
        GM_ST(uint32_t, ((uint8_t *)&t519 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t519 + 32), ((int64_t)0LL));
        uint32_t t520 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t513, &t519);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t521 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t512, t520);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t522 = gm_l0;
        void * t523 = GM_LD(void *, (((uint8_t *)t522) + 88));
        uint64_t t524 = GM_LD(uint64_t, ((((uint8_t *)t522) + 88) + 8));
        uint32_t t525 = gm_l9;
        if ((uintptr_t)t525 >= (uintptr_t)(t524)) gm_trap_index((uintptr_t)t525, t524, gm_srcdfduguk3l2aa, 80, 5);
        memmove((((uint8_t *)t523) + (uintptr_t)t525 * 88), ((uint8_t *)&F.l34), 40);
        void * t526 = (void *)((uint8_t *)&F.l41);
        gm_b16_8 t527 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
        gm_b16_8 t528 = GM_LD(gm_b16_8, ((uint8_t *)&t527));
        gm_b0_1 t529 = gm_f_extend_7hs67uj_s8bq5vr((void *)NULL, cx, NULL, t526, t528);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t530 = gm_l0;
        void * t531 = GM_LD(void *, (((uint8_t *)t530) + 88));
        uint64_t t532 = GM_LD(uint64_t, ((((uint8_t *)t530) + 88) + 8));
        uint32_t t533 = gm_l33;
        if ((uintptr_t)t533 >= (uintptr_t)(t532)) gm_trap_index((uintptr_t)t533, t532, gm_srcdfduguk3l2aa, 82, 5);
        memmove((((uint8_t *)t531) + (uintptr_t)t533 * 88), ((uint8_t *)&F.l41), 40);
        void * t534 = gm_l0;
        gm_b16_8 t535 = GM_LD(gm_b16_8, (((uint8_t *)t534) + 128));
        gm_l56 = t535;
        gm_l57 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t537 = gm_l57;
                uint64_t t538 = GM_LD(uint64_t, (((uint8_t *)&gm_l56) + 8));
                uint8_t t539 = (t537 < t538);
                if (!t539) {
                    goto gm_lb67;
                }
                {
                    void * t540 = GM_LD(void *, ((uint8_t *)&gm_l56));
                    uint64_t t541 = GM_LD(uint64_t, (((uint8_t *)&gm_l56) + 8));
                    uint64_t t542 = gm_l57;
                    {
                        {
                            uint32_t t543 = GM_LD(uint32_t, (((uint8_t *)t540) + (uintptr_t)t542 * 4));
                            gm_l58 = t543;
                            gm_l60 = ((uint64_t)0ULL);
                            void * t544 = gm_l0;
                            void * t545 = GM_LD(void *, (((uint8_t *)t544) + 88));
                            uint64_t t546 = GM_LD(uint64_t, ((((uint8_t *)t544) + 88) + 8));
                            uint32_t t547 = gm_l58;
                            if ((uintptr_t)t547 >= (uintptr_t)(t546)) gm_trap_index((uintptr_t)t547, t546, gm_srcdfduguk3l2aa, 84, 36);
                            uint64_t t548 = GM_LD(uint64_t, (((((uint8_t *)t545) + (uintptr_t)t547 * 88) + 40) + 8));
                            gm_l59 = t548;
                            {
                                for (;;) {
                                    uint64_t t550 = gm_l60;
                                    uint64_t t551 = gm_l59;
                                    uint8_t t552 = (t550 < t551);
                                    if (!t552) {
                                        goto gm_lb72;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t553 = gm_l60;
                                                gm_l61 = t553;
                                                void * t554 = gm_l0;
                                                void * t555 = GM_LD(void *, (((uint8_t *)t554) + 88));
                                                uint64_t t556 = GM_LD(uint64_t, ((((uint8_t *)t554) + 88) + 8));
                                                uint32_t t557 = gm_l58;
                                                if ((uintptr_t)t557 >= (uintptr_t)(t556)) gm_trap_index((uintptr_t)t557, t556, gm_srcdfduguk3l2aa, 84, 63);
                                                void * t558 = GM_LD(void *, ((((uint8_t *)t555) + (uintptr_t)t557 * 88) + 40));
                                                uint64_t t559 = GM_LD(uint64_t, (((((uint8_t *)t555) + (uintptr_t)t557 * 88) + 40) + 8));
                                                uint64_t t560 = gm_l61;
                                                if ((uintptr_t)t560 >= (uintptr_t)(t559)) gm_trap_index((uintptr_t)t560, t559, gm_srcdfduguk3l2aa, 84, 63);
                                                uint32_t t561 = GM_LD(uint32_t, (((uint8_t *)t558) + (uintptr_t)t560 * 4));
                                                uint32_t t562 = gm_l9;
                                                uint8_t t563 = ((t561 == t562));
                                                if (t563) {
                                                    void * t564 = gm_l0;
                                                    void * t565 = GM_LD(void *, (((uint8_t *)t564) + 88));
                                                    uint64_t t566 = GM_LD(uint64_t, ((((uint8_t *)t564) + 88) + 8));
                                                    uint32_t t567 = gm_l58;
                                                    if ((uintptr_t)t567 >= (uintptr_t)(t566)) gm_trap_index((uintptr_t)t567, t566, gm_srcdfduguk3l2aa, 84, 95);
                                                    void * t568 = GM_LD(void *, ((((uint8_t *)t565) + (uintptr_t)t567 * 88) + 40));
                                                    uint64_t t569 = GM_LD(uint64_t, (((((uint8_t *)t565) + (uintptr_t)t567 * 88) + 40) + 8));
                                                    uint64_t t570 = gm_l61;
                                                    if ((uintptr_t)t570 >= (uintptr_t)(t569)) gm_trap_index((uintptr_t)t570, t569, gm_srcdfduguk3l2aa, 84, 95);
                                                    uint32_t t571 = gm_l33;
                                                    GM_ST(uint32_t, (((uint8_t *)t568) + (uintptr_t)t570 * 4), t571);
                                                }
                                                goto gm_lb75;
                                            }
gm_lb76:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 84, 24);
                                        }
gm_lb75:;
                                    }
gm_lb74:;
                                    uint64_t t572 = gm_l60;
                                    uint64_t t573 = (uint64_t)((uint64_t)t572 + (uint64_t)((uint64_t)1ULL));
                                    gm_l60 = t573;
                                }
                            }
gm_lb72:;
                            goto gm_lb70;
                        }
gm_lb71:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 84, 5);
                    }
gm_lb70:;
                }
gm_lb69:;
                uint64_t t574 = gm_l57;
                uint64_t t575 = (uint64_t)((uint64_t)t574 + (uint64_t)((uint64_t)1ULL));
                gm_l57 = t575;
            }
        }
gm_lb67:;
    }
    {
        void * t576 = gm_l0;
        void * t577 = GM_LD(void *, (((uint8_t *)t576) + 88));
        uint64_t t578 = GM_LD(uint64_t, ((((uint8_t *)t576) + 88) + 8));
        uint32_t t579 = gm_l33;
        if ((uintptr_t)t579 >= (uintptr_t)(t578)) gm_trap_index((uintptr_t)t579, t578, gm_srcdfduguk3l2aa, 85, 5);
        void * t580 = (void *)((((uint8_t *)t577) + (uintptr_t)t579 * 88) + 40);
        uint32_t t581 = gm_l9;
        gm_b0_1 t582 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t580, t581);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t583 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
        gm_l62 = t583;
        gm_l63 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t585 = gm_l63;
                uint64_t t586 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                uint8_t t587 = (t585 < t586);
                if (!t587) {
                    goto gm_lb77;
                }
                {
                    void * t588 = GM_LD(void *, ((uint8_t *)&gm_l62));
                    uint64_t t589 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                    uint64_t t590 = gm_l63;
                    {
                        {
                            gm_thpdbp3q7rdrc t591 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)t588) + (uintptr_t)t590 * 16));
                            gm_l64 = t591;
                            void * t592 = gm_l0;
                            void * t593 = GM_LD(void *, (((uint8_t *)t592) + 88));
                            uint64_t t594 = GM_LD(uint64_t, ((((uint8_t *)t592) + 88) + 8));
                            uint32_t t595 = gm_l33;
                            if ((uintptr_t)t595 >= (uintptr_t)(t594)) gm_trap_index((uintptr_t)t595, t594, gm_srcdfduguk3l2aa, 86, 22);
                            void * t596 = (void *)((((uint8_t *)t593) + (uintptr_t)t595 * 88) + 40);
                            uint32_t t597 = GM_LD(uint32_t, ((uint8_t *)&gm_l64));
                            gm_b0_1 t598 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t596, t597);
                            if (gm_unw.kind) {
                                goto gm_ll584;
                            }
                            goto gm_lb80;
                        }
gm_lb81:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 86, 5);
                    }
gm_lb80:;
                }
gm_lb79:;
                uint64_t t599 = gm_l63;
                uint64_t t600 = (uint64_t)((uint64_t)t599 + (uint64_t)((uint64_t)1ULL));
                gm_l63 = t600;
            }
        }
        goto gm_ls601;
gm_ll584:;
        if (gm_unw.frame == &F.h && gm_unw.label == 14) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb77; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb79; }
        }
        goto gm_lad;
gm_ls601:;
gm_lb77:;
        uint32_t t602 = gm_l24;
        uint8_t t603 = (!(t602 == ((uint32_t)4294967295ULL)));
        if (t603) {
            void * t604 = gm_l0;
            gm_b16_8 t605 = GM_LD(gm_b16_8, (((uint8_t *)t604) + 128));
            gm_l65 = t605;
            gm_l66 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t607 = gm_l66;
                    uint64_t t608 = GM_LD(uint64_t, (((uint8_t *)&gm_l65) + 8));
                    uint8_t t609 = (t607 < t608);
                    if (!t609) {
                        goto gm_lb82;
                    }
                    {
                        void * t610 = GM_LD(void *, ((uint8_t *)&gm_l65));
                        uint64_t t611 = GM_LD(uint64_t, (((uint8_t *)&gm_l65) + 8));
                        uint64_t t612 = gm_l66;
                        {
                            {
                                uint32_t t613 = GM_LD(uint32_t, (((uint8_t *)t610) + (uintptr_t)t612 * 4));
                                gm_l67 = t613;
                                void * t614 = gm_l0;
                                uint32_t t615 = gm_l67;
                                void * t616 = gm_f_terminator_vfgmu2g(t614, t615);
                                gm_l68 = t616;
                                void * t617 = gm_l68;
                                gm_t9qkh0rsooc8d t618 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t617));
                                uint8_t t619 = GM_LD(uint8_t, (((uint8_t *)&t618) + 0));
                                uint8_t t620 = (uint8_t)(!(t619 == ((uint8_t)78ULL)));
                                gm_t9qkh0rsooc8d t621;
                                GM_ST(uint8_t, ((uint8_t *)&t621 + 0), ((uint8_t)78ULL));
                                if (t620) {
                                    goto gm_lb84;
                                }
                                void * t622 = gm_l68;
                                uint32_t t623 = GM_LD(uint32_t, (((uint8_t *)t622) + 8));
                                gm_l69 = t623;
                                void * t624 = gm_l0;
                                void * t625 = GM_LD(void *, (((uint8_t *)t624) + 88));
                                uint64_t t626 = GM_LD(uint64_t, ((((uint8_t *)t624) + 88) + 8));
                                uint32_t t627 = gm_l67;
                                if ((uintptr_t)t627 >= (uintptr_t)(t626)) gm_trap_index((uintptr_t)t627, t626, gm_srcdfduguk3l2aa, 93, 21);
                                void * t628 = (void *)(((uint8_t *)t625) + (uintptr_t)t627 * 88);
                                gm_t9805qtonbsag t629 = gm_f_pop_570g79n(t628);
                                gm_l95 = t629;
                                uint8_t t630 = (uint8_t)((((uint8_t *)&gm_l95))[4] != 0);
                                if (!t630) gm_trap("unwrap of null", gm_srcdfduguk3l2aa, 93, 21);
                                uint32_t t631 = GM_LD(uint32_t, ((uint8_t *)&gm_l95));
                                gm_l70 = t631;
                                void * t632 = gm_l0;
                                void * t633 = gm_l0;
                                void * t634 = GM_LD(void *, (((uint8_t *)t633) + 8));
                                uint64_t t635 = GM_LD(uint64_t, ((((uint8_t *)t633) + 8) + 8));
                                uint32_t t636 = gm_l24;
                                if ((uintptr_t)t636 >= (uintptr_t)(t635)) gm_trap_index((uintptr_t)t636, t635, gm_srcdfduguk3l2aa, 94, 38);
                                gm_t9qkh0rsooc8d t637 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t634) + (uintptr_t)t636 * 40));
                                gm_t9qkh0rsooc8d t638 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                gm_t9qkh0rsooc8d t639 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t640 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t641 = gm_l52;
                                uint32_t t642 = gm_l69;
                                gm_tv02ib90236ti t643;
                                GM_ST(uint8_t, (uint8_t *)&t643 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t643 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t643 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t643 + 0), t637);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t643 + 1), t638);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t643 + 2), t639);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t643 + 3), t640);
                                GM_ST(uint8_t, ((uint8_t *)&t643 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 8), t641);
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 12), t642);
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t643 + 32), ((int64_t)0LL));
                                uint32_t t644 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t632, &t643);
                                if (gm_unw.kind) {
                                    goto gm_ll606;
                                }
                                gm_l71 = t644;
                                void * t645 = gm_l0;
                                void * t646 = GM_LD(void *, (((uint8_t *)t645) + 88));
                                uint64_t t647 = GM_LD(uint64_t, ((((uint8_t *)t645) + 88) + 8));
                                uint32_t t648 = gm_l67;
                                if ((uintptr_t)t648 >= (uintptr_t)(t647)) gm_trap_index((uintptr_t)t648, t647, gm_srcdfduguk3l2aa, 95, 13);
                                void * t649 = (void *)(((uint8_t *)t646) + (uintptr_t)t648 * 88);
                                uint32_t t650 = gm_l71;
                                gm_b0_1 t651 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t649, t650);
                                if (gm_unw.kind) {
                                    goto gm_ll606;
                                }
                                void * t652 = gm_l0;
                                void * t653 = GM_LD(void *, (((uint8_t *)t652) + 88));
                                uint64_t t654 = GM_LD(uint64_t, ((((uint8_t *)t652) + 88) + 8));
                                uint32_t t655 = gm_l67;
                                if ((uintptr_t)t655 >= (uintptr_t)(t654)) gm_trap_index((uintptr_t)t655, t654, gm_srcdfduguk3l2aa, 96, 13);
                                void * t656 = (void *)(((uint8_t *)t653) + (uintptr_t)t655 * 88);
                                uint32_t t657 = gm_l70;
                                gm_b0_1 t658 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t656, t657);
                                if (gm_unw.kind) {
                                    goto gm_ll606;
                                }
                                void * t659 = gm_l0;
                                void * t660 = GM_LD(void *, (((uint8_t *)t659) + 8));
                                uint64_t t661 = GM_LD(uint64_t, ((((uint8_t *)t659) + 8) + 8));
                                uint32_t t662 = gm_l70;
                                if ((uintptr_t)t662 >= (uintptr_t)(t661)) gm_trap_index((uintptr_t)t662, t661, gm_srcdfduguk3l2aa, 97, 13);
                                uint32_t t663 = gm_l71;
                                GM_ST(uint32_t, ((((uint8_t *)t660) + (uintptr_t)t662 * 40) + 8), t663);
                                goto gm_lb85;
                            }
gm_lb86:;
                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 89, 9);
                        }
gm_lb85:;
                    }
gm_lb84:;
                    uint64_t t664 = gm_l66;
                    uint64_t t665 = (uint64_t)((uint64_t)t664 + (uint64_t)((uint64_t)1ULL));
                    gm_l66 = t665;
                }
            }
            goto gm_ls666;
gm_ll606:;
            if (gm_unw.frame == &F.h && gm_unw.label == 15) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb82; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb84; }
            }
            goto gm_lad;
gm_ls666:;
gm_lb82:;
        }
    }
    {
        gm_b16_8 t667 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
        gm_b16_8 t668 = GM_LD(gm_b16_8, ((uint8_t *)&t667));
        gm_l72 = t668;
        gm_l73 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t670 = gm_l73;
                uint64_t t671 = GM_LD(uint64_t, (((uint8_t *)&gm_l72) + 8));
                uint8_t t672 = (t670 < t671);
                if (!t672) {
                    goto gm_lb87;
                }
                {
                    uint64_t t673 = gm_l73;
                    void * t674 = GM_LD(void *, ((uint8_t *)&gm_l72));
                    uint64_t t675 = GM_LD(uint64_t, (((uint8_t *)&gm_l72) + 8));
                    uint64_t t676 = gm_l73;
                    gm_thpdbp3q7rdrc t677 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)t674) + (uintptr_t)t676 * 16));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l96 + 0), t673);
                    GM_ST(gm_thpdbp3q7rdrc, ((uint8_t *)&gm_l96 + 8), t677);
                    {
                        {
                            uint64_t t678 = GM_LD(uint64_t, ((uint8_t *)&gm_l96));
                            gm_l74 = t678;
                            gm_thpdbp3q7rdrc t679 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)&gm_l96) + 8));
                            gm_l75 = t679;
                            void * t680 = gm_l0;
                            void * t681 = GM_LD(void *, (((uint8_t *)t680) + 88));
                            uint64_t t682 = GM_LD(uint64_t, ((((uint8_t *)t680) + 88) + 8));
                            uint32_t t683 = GM_LD(uint32_t, ((uint8_t *)&gm_l75));
                            if ((uintptr_t)t683 >= (uintptr_t)(t682)) gm_trap_index((uintptr_t)t683, t682, gm_srcdfduguk3l2aa, 101, 16);
                            void * t684 = (void *)(((uint8_t *)t681) + (uintptr_t)t683 * 88);
                            gm_l76 = t684;
                            void * t685 = gm_l76;
                            gm_t9805qtonbsag t686 = gm_f_pop_570g79n(t685);
                            uint32_t t687 = gm_l24;
                            uint8_t t688 = (!(t687 == ((uint32_t)4294967295ULL)));
                            if (t688) {
                                uint32_t t689 = gm_l52;
                                gm_l77 = t689;
                                uint32_t t690 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 8));
                                uint8_t t691 = (!(t690 == ((uint32_t)4294967295ULL)));
                                if (t691) {
                                    {
                                        void * t692 = gm_l0;
                                        void * t693 = GM_LD(void *, (((uint8_t *)t692) + 8));
                                        uint64_t t694 = GM_LD(uint64_t, ((((uint8_t *)t692) + 8) + 8));
                                        uint32_t t695 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 8));
                                        if ((uintptr_t)t695 >= (uintptr_t)(t694)) gm_trap_index((uintptr_t)t695, t694, gm_srcdfduguk3l2aa, 106, 22);
                                        memmove(((uint8_t *)&F.l78), (((uint8_t *)t693) + (uintptr_t)t695 * 40), 40);
                                    }
                                    {
                                        void * t696 = gm_l0;
                                        gm_t9qkh0rsooc8d t697 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l78));
                                        gm_t9qkh0rsooc8d t698 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                        gm_t9qkh0rsooc8d t699 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                        gm_t9qkh0rsooc8d t700 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                        uint32_t t701 = gm_l52;
                                        uint32_t t702 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 12));
                                        uint32_t t703 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 12));
                                        uint8_t t704 = ((t703 == ((uint32_t)4294967295ULL)));
                                        if (t704) {
                                            int64_t t705 = GM_LD(int64_t, (((uint8_t *)&F.l78) + 32));
                                            gm_l97 = t705;
                                        } else {
                                            gm_l97 = ((int64_t)0LL);
                                        }
                                        int64_t t706 = gm_l97;
                                        gm_tv02ib90236ti t707;
                                        GM_ST(uint8_t, (uint8_t *)&t707 + 5, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t707 + 6, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t707 + 28, 0);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 0), t697);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 1), t698);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 2), t699);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 3), t700);
                                        GM_ST(uint8_t, ((uint8_t *)&t707 + 4), ((uint8_t)1ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 8), t701);
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 12), t702);
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 16), ((uint32_t)4294967295ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 20), ((uint32_t)0ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 24), ((uint32_t)0ULL));
                                        GM_ST(int64_t, ((uint8_t *)&t707 + 32), t706);
                                        uint32_t t708 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t696, &t707);
                                        if (gm_unw.kind) {
                                            goto gm_ll669;
                                        }
                                        gm_l77 = t708;
                                    }
                                    void * t709 = gm_l76;
                                    uint32_t t710 = gm_l77;
                                    gm_b0_1 t711 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t709, t710);
                                    if (gm_unw.kind) {
                                        goto gm_ll669;
                                    }
                                }
                                void * t712 = gm_l0;
                                void * t713 = GM_LD(void *, (((uint8_t *)t712) + 48));
                                uint64_t t714 = GM_LD(uint64_t, ((((uint8_t *)t712) + 48) + 8));
                                void * t715 = gm_l0;
                                void * t716 = GM_LD(void *, (((uint8_t *)t715) + 8));
                                uint64_t t717 = GM_LD(uint64_t, ((((uint8_t *)t715) + 8) + 8));
                                uint32_t t718 = gm_l52;
                                if ((uintptr_t)t718 >= (uintptr_t)(t717)) gm_trap_index((uintptr_t)t718, t717, gm_srcdfduguk3l2aa, 110, 20);
                                uint32_t t719 = GM_LD(uint32_t, ((((uint8_t *)t716) + (uintptr_t)t718 * 40) + 20));
                                uint64_t t720 = gm_l74;
                                uint64_t r721; bool o722 = __builtin_add_overflow(t720, ((uint64_t)1ULL), &r721);
                                if (o722) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 110, 39);
                                uint64_t t723 = r721;
                                if (!((uint64_t)(t723) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcdfduguk3l2aa, 110, 38);
                                uint32_t t724 = (uint32_t)t723;
                                uint32_t r725; bool o726 = __builtin_add_overflow(t719, t724, &r725);
                                if (o726) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 110, 20);
                                uint32_t t727 = r725;
                                if ((uintptr_t)t727 >= (uintptr_t)(t714)) gm_trap_index((uintptr_t)t727, t714, gm_srcdfduguk3l2aa, 110, 13);
                                uint32_t t728 = gm_l77;
                                GM_ST(uint32_t, (((uint8_t *)t713) + (uintptr_t)t727 * 4), t728);
                            }
                            {
                                void * t729 = gm_l76;
                                void * t730 = gm_l0;
                                gm_t9qkh0rsooc8d t731 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                gm_t9qkh0rsooc8d t732 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t733 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t734 = gm_l33;
                                gm_t9qkh0rsooc8d t735;
                                GM_ST(uint8_t, ((uint8_t *)&t735 + 0), ((uint8_t)72ULL));
                                gm_tv02ib90236ti t736;
                                GM_ST(uint8_t, (uint8_t *)&t736 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t736 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t736 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t736 + 0), t735);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t736 + 1), t731);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t736 + 2), t732);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t736 + 3), t733);
                                GM_ST(uint8_t, ((uint8_t *)&t736 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 20), t734);
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t736 + 32), ((int64_t)0LL));
                                uint32_t t737 = gm_f_new_ins_0iqo16j_s8bq5vr((void *)NULL, cx, NULL, t730, &t736);
                                if (gm_unw.kind) {
                                    goto gm_ll669;
                                }
                                gm_b0_1 t738 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t729, t737);
                                if (gm_unw.kind) {
                                    goto gm_ll669;
                                }
                            }
                            {
                                void * t739 = gm_l0;
                                void * t740 = GM_LD(void *, (((uint8_t *)t739) + 8));
                                uint64_t t741 = GM_LD(uint64_t, ((((uint8_t *)t739) + 8) + 8));
                                uint32_t t742 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 4));
                                if ((uintptr_t)t742 >= (uintptr_t)(t741)) gm_trap_index((uintptr_t)t742, t741, gm_srcdfduguk3l2aa, 114, 9);
                                gm_t9qkh0rsooc8d t743 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                gm_t9qkh0rsooc8d t744 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t745 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                gm_t9qkh0rsooc8d t746;
                                GM_ST(uint8_t, ((uint8_t *)&t746 + 0), ((uint8_t)1ULL));
                                gm_tv02ib90236ti t747;
                                GM_ST(uint8_t, (uint8_t *)&t747 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t747 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t747 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t747 + 0), t746);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t747 + 1), t743);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t747 + 2), t744);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t747 + 3), t745);
                                GM_ST(uint8_t, ((uint8_t *)&t747 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t747 + 32), ((int64_t)0LL));
                                GM_ST(gm_tv02ib90236ti, (((uint8_t *)t740) + (uintptr_t)t742 * 40), t747);
                            }
                            goto gm_lb90;
                        }
gm_lb91:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 100, 5);
                    }
gm_lb90:;
                }
gm_lb89:;
                uint64_t t748 = gm_l73;
                uint64_t t749 = (uint64_t)((uint64_t)t748 + (uint64_t)((uint64_t)1ULL));
                gm_l73 = t749;
            }
        }
        goto gm_ls750;
gm_ll669:;
        if (gm_unw.frame == &F.h && gm_unw.label == 16) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb87; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb89; }
        }
        goto gm_lad;
gm_ls750:;
gm_lb87:;
    }
    {
        gm_closure t751 = ((gm_closure){(void *)gm_f_now_3avmp4t, (void *)&F.h, cx});
        gm_l79 = t751;
        void * t752 = gm_l0;
        gm_b16_8 t753 = GM_LD(gm_b16_8, (((uint8_t *)t752) + 128));
        gm_l80 = t753;
        gm_l81 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t755 = gm_l81;
                uint64_t t756 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                uint8_t t757 = (t755 < t756);
                if (!t757) {
                    goto gm_lb92;
                }
                {
                    void * t758 = GM_LD(void *, ((uint8_t *)&gm_l80));
                    uint64_t t759 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                    uint64_t t760 = gm_l81;
                    {
                        {
                            uint32_t t761 = GM_LD(uint32_t, (((uint8_t *)t758) + (uintptr_t)t760 * 4));
                            gm_l82 = t761;
                            void * t762 = gm_l0;
                            void * t763 = GM_LD(void *, (((uint8_t *)t762) + 88));
                            uint64_t t764 = GM_LD(uint64_t, ((((uint8_t *)t762) + 88) + 8));
                            uint32_t t765 = gm_l82;
                            if ((uintptr_t)t765 >= (uintptr_t)(t764)) gm_trap_index((uintptr_t)t765, t764, gm_srcdfduguk3l2aa, 119, 18);
                            gm_b16_8 t766 = GM_LD(gm_b16_8, (((uint8_t *)t763) + (uintptr_t)t765 * 88));
                            gm_l83 = t766;
                            gm_l84 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t768 = gm_l84;
                                    uint64_t t769 = GM_LD(uint64_t, (((uint8_t *)&gm_l83) + 8));
                                    uint8_t t770 = (t768 < t769);
                                    if (!t770) {
                                        goto gm_lb97;
                                    }
                                    {
                                        void * t771 = GM_LD(void *, ((uint8_t *)&gm_l83));
                                        uint64_t t772 = GM_LD(uint64_t, (((uint8_t *)&gm_l83) + 8));
                                        uint64_t t773 = gm_l84;
                                        {
                                            {
                                                uint32_t t774 = GM_LD(uint32_t, (((uint8_t *)t771) + (uintptr_t)t773 * 4));
                                                gm_l85 = t774;
                                                void * t775 = gm_l0;
                                                void * t776 = GM_LD(void *, (((uint8_t *)t775) + 8));
                                                uint64_t t777 = GM_LD(uint64_t, ((((uint8_t *)t775) + 8) + 8));
                                                uint32_t t778 = gm_l85;
                                                if ((uintptr_t)t778 >= (uintptr_t)(t777)) gm_trap_index((uintptr_t)t778, t777, gm_srcdfduguk3l2aa, 120, 19);
                                                void * t779 = (void *)(((uint8_t *)t776) + (uintptr_t)t778 * 40);
                                                gm_l86 = t779;
                                                void * t780 = gm_l86;
                                                gm_closure t781 = gm_l79;
                                                void * t782 = gm_l86;
                                                uint32_t t783 = GM_LD(uint32_t, (((uint8_t *)t782) + 8));
                                                gm_closure t784 = t781;
                                                gm_node *ccx785 = t784.cx;
                                                void * t786 = t784.code;
                                                uint32_t t787;
                                                if (GM_PTR_TAGGED(t786)) {
                                                    t787 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t786))(t783);
                                                } else {
                                                    t787 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t786)(t784.env, ccx785, NULL, t783);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll767;
                                                }
                                                GM_ST(uint32_t, (((uint8_t *)t780) + 8), t787);
                                                void * t788 = gm_l86;
                                                gm_closure t789 = gm_l79;
                                                void * t790 = gm_l86;
                                                uint32_t t791 = GM_LD(uint32_t, (((uint8_t *)t790) + 12));
                                                gm_closure t792 = t789;
                                                gm_node *ccx793 = t792.cx;
                                                void * t794 = t792.code;
                                                uint32_t t795;
                                                if (GM_PTR_TAGGED(t794)) {
                                                    t795 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t794))(t791);
                                                } else {
                                                    t795 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t794)(t792.env, ccx793, NULL, t791);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll767;
                                                }
                                                GM_ST(uint32_t, (((uint8_t *)t788) + 12), t795);
                                                void * t796 = gm_l86;
                                                gm_t9qkh0rsooc8d t797 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t796));
                                                uint8_t t798 = GM_LD(uint8_t, (((uint8_t *)&t797) + 0));
                                                uint8_t t799 = (uint8_t)(!(t798 == ((uint8_t)77ULL)));
                                                gm_t9qkh0rsooc8d t800;
                                                GM_ST(uint8_t, ((uint8_t *)&t800 + 0), ((uint8_t)77ULL));
                                                if (t799) {
                                                    void * t801 = gm_l86;
                                                    gm_closure t802 = gm_l79;
                                                    void * t803 = gm_l86;
                                                    uint32_t t804 = GM_LD(uint32_t, (((uint8_t *)t803) + 16));
                                                    gm_closure t805 = t802;
                                                    gm_node *ccx806 = t805.cx;
                                                    void * t807 = t805.code;
                                                    uint32_t t808;
                                                    if (GM_PTR_TAGGED(t807)) {
                                                        t808 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t807))(t804);
                                                    } else {
                                                        t808 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t807)(t805.env, ccx806, NULL, t804);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll767;
                                                    }
                                                    GM_ST(uint32_t, (((uint8_t *)t801) + 16), t808);
                                                }
                                                void * t809 = gm_l86;
                                                gm_t9qkh0rsooc8d t810 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t809));
                                                uint8_t t811 = gm_f_has_args_f3uehb5(t810);
                                                uint8_t t812 = (uint8_t)!t811;
                                                if (t812) {
                                                    goto gm_lb99;
                                                }
                                                gm_l88 = ((uint32_t)0ULL);
                                                void * t813 = gm_l86;
                                                uint32_t t814 = GM_LD(uint32_t, (((uint8_t *)t813) + 24));
                                                gm_l87 = t814;
                                                {
                                                    for (;;) {
                                                        uint32_t t816 = gm_l88;
                                                        uint32_t t817 = gm_l87;
                                                        uint8_t t818 = (t816 < t817);
                                                        if (!t818) {
                                                            goto gm_lb102;
                                                        }
                                                        {
                                                            {
                                                                {
                                                                    uint32_t t819 = gm_l88;
                                                                    gm_l89 = t819;
                                                                    {
                                                                        {
                                                                            uint32_t t820 = gm_l82;
                                                                            uint32_t t821 = gm_l33;
                                                                            uint8_t t822 = ((t820 == t821));
                                                                            if (!t822) {
                                                                                goto gm_lb108;
                                                                            }
                                                                            uint32_t t823 = gm_l89;
                                                                            uint8_t t824 = ((t823 == ((uint32_t)0ULL)));
                                                                            if (!t824) {
                                                                                goto gm_lb108;
                                                                            }
                                                                            void * t825 = gm_l86;
                                                                            gm_t9qkh0rsooc8d t826 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t825));
                                                                            uint8_t t827 = GM_LD(uint8_t, (((uint8_t *)&t826) + 0));
                                                                            uint8_t t828 = (uint8_t)((t827 == ((uint8_t)7ULL)));
                                                                            if (!t828) {
                                                                                goto gm_lb108;
                                                                            }
                                                                            goto gm_lb104;
                                                                        }
gm_lb108:;
                                                                    }
gm_lb107:;
                                                                    void * t829 = gm_l0;
                                                                    void * t830 = GM_LD(void *, (((uint8_t *)t829) + 48));
                                                                    uint64_t t831 = GM_LD(uint64_t, ((((uint8_t *)t829) + 48) + 8));
                                                                    void * t832 = gm_l86;
                                                                    uint32_t t833 = GM_LD(uint32_t, (((uint8_t *)t832) + 20));
                                                                    uint32_t t834 = gm_l89;
                                                                    uint32_t r835; bool o836 = __builtin_add_overflow(t833, t834, &r835);
                                                                    if (o836) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 128, 24);
                                                                    uint32_t t837 = r835;
                                                                    if ((uintptr_t)t837 >= (uintptr_t)(t831)) gm_trap_index((uintptr_t)t837, t831, gm_srcdfduguk3l2aa, 128, 17);
                                                                    gm_closure t838 = gm_l79;
                                                                    void * t839 = gm_l0;
                                                                    void * t840 = GM_LD(void *, (((uint8_t *)t839) + 48));
                                                                    uint64_t t841 = GM_LD(uint64_t, ((((uint8_t *)t839) + 48) + 8));
                                                                    void * t842 = gm_l86;
                                                                    uint32_t t843 = GM_LD(uint32_t, (((uint8_t *)t842) + 20));
                                                                    uint32_t t844 = gm_l89;
                                                                    uint32_t r845; bool o846 = __builtin_add_overflow(t843, t844, &r845);
                                                                    if (o846) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 128, 46);
                                                                    uint32_t t847 = r845;
                                                                    if ((uintptr_t)t847 >= (uintptr_t)(t841)) gm_trap_index((uintptr_t)t847, t841, gm_srcdfduguk3l2aa, 128, 39);
                                                                    uint32_t t848 = GM_LD(uint32_t, (((uint8_t *)t840) + (uintptr_t)t847 * 4));
                                                                    gm_closure t849 = t838;
                                                                    gm_node *ccx850 = t849.cx;
                                                                    void * t851 = t849.code;
                                                                    uint32_t t852;
                                                                    if (GM_PTR_TAGGED(t851)) {
                                                                        t852 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t851))(t848);
                                                                    } else {
                                                                        t852 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t851)(t849.env, ccx850, NULL, t848);
                                                                    }
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll815;
                                                                    }
                                                                    GM_ST(uint32_t, (((uint8_t *)t830) + (uintptr_t)t837 * 4), t852);
                                                                    goto gm_lb105;
                                                                }
gm_lb106:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 125, 13);
                                                            }
gm_lb105:;
                                                        }
gm_lb104:;
                                                        uint32_t t853 = gm_l88;
                                                        uint32_t t854 = (uint32_t)((uint32_t)t853 + (uint32_t)((uint32_t)1ULL));
                                                        gm_l88 = t854;
                                                    }
                                                }
                                                goto gm_ls855;
gm_ll815:;
                                                if (gm_unw.frame == &F.h && gm_unw.label == 19) {
                                                if (gm_unw.kind == GM_BREAK) {
                                                gm_unw.kind = GM_NONE; goto gm_lb102; }
                                                if (gm_unw.kind == GM_CONTINUE) {
                                                gm_unw.kind = GM_NONE; goto gm_lb104; }
                                                }
                                                goto gm_ll767;
gm_ls855:;
gm_lb102:;
                                                goto gm_lb100;
                                            }
gm_lb101:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 119, 9);
                                        }
gm_lb100:;
                                    }
gm_lb99:;
                                    uint64_t t856 = gm_l84;
                                    uint64_t t857 = (uint64_t)((uint64_t)t856 + (uint64_t)((uint64_t)1ULL));
                                    gm_l84 = t857;
                                }
                            }
                            goto gm_ls858;
gm_ll767:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 18) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb97; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb99; }
                            }
                            goto gm_ll754;
gm_ls858:;
gm_lb97:;
                            goto gm_lb95;
                        }
gm_lb96:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 118, 5);
                    }
gm_lb95:;
                }
gm_lb94:;
                uint64_t t859 = gm_l81;
                uint64_t t860 = (uint64_t)((uint64_t)t859 + (uint64_t)((uint64_t)1ULL));
                gm_l81 = t860;
            }
        }
        goto gm_ls861;
gm_ll754:;
        if (gm_unw.frame == &F.h && gm_unw.label == 17) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb92; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb94; }
        }
        goto gm_lad;
gm_ls861:;
gm_lb92:;
    }
    {
        void * t862 = gm_l0;
        gm_b0_1 t863 = gm_f_update_preds_3o2akde_s8bq5vr((void *)NULL, cx, NULL, t862);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)1);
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
__attribute__((aligned(4))) uint8_t gm_f_loop_tail_calls_vtgmj1v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_loop_tail_calls_vtgmj1v F;
    void * gm_l0; /* f */
    uint8_t gm_l1; /* calls */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* b */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* v */
    void * gm_l8; /* i */
    uint32_t gm_l9; /* start */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint32_t gm_l12; /* b */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint32_t gm_l15; /* v */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* b */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint32_t gm_l22; /* v */
    uint32_t gm_l24; /* sum */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint32_t gm_l27; /* b */
    gm_thpdbp3q7rdrc gm_l28; /* t */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint32_t gm_l31; /* b */
    void * gm_l32; /* r */
    uint32_t gm_l33; /* head */
    gm_b16_8 gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint32_t gm_l38; /* v */
    uint32_t gm_l39; /* n */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint32_t gm_l44; /* v */
    uint32_t gm_l46; /* at */
    gm_b16_8 gm_l47; /* <tmp> */
    uint64_t gm_l48; /* <tmp> */
    gm_thpdbp3q7rdrc gm_l49; /* t */
    uint32_t gm_l50; /* p */
    uint32_t gm_l51; /* first */
    uint32_t gm_l52; /* so_far */
    uint32_t gm_l53; /* at */
    gm_b16_8 gm_l54; /* <tmp> */
    uint64_t gm_l55; /* <tmp> */
    gm_b16_8 gm_l56; /* <tmp> */
    uint64_t gm_l57; /* <tmp> */
    uint32_t gm_l58; /* b */
    uint64_t gm_l59; /* <tmp> */
    uint64_t gm_l60; /* <tmp> */
    uint64_t gm_l61; /* k */
    gm_b16_8 gm_l62; /* <tmp> */
    uint64_t gm_l63; /* <tmp> */
    gm_thpdbp3q7rdrc gm_l64; /* t */
    gm_b16_8 gm_l65; /* <tmp> */
    uint64_t gm_l66; /* <tmp> */
    uint32_t gm_l67; /* b */
    void * gm_l68; /* r */
    uint32_t gm_l69; /* v */
    uint32_t gm_l70; /* jump */
    uint32_t gm_l71; /* all */
    gm_b16_8 gm_l72; /* <tmp> */
    uint64_t gm_l73; /* <tmp> */
    uint64_t gm_l74; /* k */
    gm_thpdbp3q7rdrc gm_l75; /* t */
    void * gm_l76; /* xs */
    uint32_t gm_l77; /* next */
    gm_closure gm_l79; /* now */
    gm_b16_8 gm_l80; /* <tmp> */
    uint64_t gm_l81; /* <tmp> */
    uint32_t gm_l82; /* b */
    gm_b16_8 gm_l83; /* <tmp> */
    uint64_t gm_l84; /* <tmp> */
    uint32_t gm_l85; /* v */
    void * gm_l86; /* i */
    uint32_t gm_l87; /* <tmp> */
    uint32_t gm_l88; /* <tmp> */
    uint32_t gm_l89; /* k */
    GM_STACK_CHECK(&F, 5618u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l90;
    uint8_t gm_l91;
    gm_trphdlptjo4b3 gm_l92;
    uint8_t gm_l93;
    uint8_t gm_l94;
    gm_t9805qtonbsag gm_l95;
    gm_t1uu63rb5qtc2 gm_l96;
    int64_t gm_l97;
    {
        gm_l1 = ((uint8_t)0);
        void * t110 = gm_l0;
        gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)t110) + 128));
        gm_l2 = t111;
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t113 = gm_l3;
                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t115 = (t113 < t114);
                if (!t115) {
                    goto gm_lb1;
                }
                {
                    void * t116 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t118 = gm_l3;
                    {
                        {
                            uint32_t t119 = GM_LD(uint32_t, (((uint8_t *)t116) + (uintptr_t)t118 * 4));
                            gm_l4 = t119;
                            void * t120 = gm_l0;
                            void * t121 = GM_LD(void *, (((uint8_t *)t120) + 88));
                            uint64_t t122 = GM_LD(uint64_t, ((((uint8_t *)t120) + 88) + 8));
                            uint32_t t123 = gm_l4;
                            if ((uintptr_t)t123 >= (uintptr_t)(t122)) gm_trap_index((uintptr_t)t123, t122, gm_srcdfduguk3l2aa, 18, 18);
                            gm_b16_8 t124 = GM_LD(gm_b16_8, (((uint8_t *)t121) + (uintptr_t)t123 * 88));
                            gm_l5 = t124;
                            gm_l6 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t126 = gm_l6;
                                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint8_t t128 = (t126 < t127);
                                    if (!t128) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t129 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                        uint64_t t131 = gm_l6;
                                        {
                                            {
                                                uint32_t t132 = GM_LD(uint32_t, (((uint8_t *)t129) + (uintptr_t)t131 * 4));
                                                gm_l7 = t132;
                                                void * t133 = gm_l0;
                                                void * t134 = GM_LD(void *, (((uint8_t *)t133) + 8));
                                                uint64_t t135 = GM_LD(uint64_t, ((((uint8_t *)t133) + 8) + 8));
                                                uint32_t t136 = gm_l7;
                                                if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_srcdfduguk3l2aa, 19, 19);
                                                void * t137 = (void *)(((uint8_t *)t134) + (uintptr_t)t136 * 40);
                                                gm_l8 = t137;
                                                {
                                                    {
                                                        void * t138 = gm_l8;
                                                        gm_t9qkh0rsooc8d t139 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t138));
                                                        uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&t139) + 0));
                                                        uint8_t t141 = (uint8_t)((t140 == ((uint8_t)65ULL)));
                                                        if (!t141) {
                                                            goto gm_lb12;
                                                        }
                                                        void * t142 = gm_l8;
                                                        uint32_t t143 = GM_LD(uint32_t, (((uint8_t *)t142) + 8));
                                                        uint8_t t144 = ((t143 == ((uint32_t)4294967295ULL)));
                                                        if (!t144) {
                                                            goto gm_lb12;
                                                        }
                                                        void * t145 = gm_l8;
                                                        int64_t t146 = GM_LD(int64_t, (((uint8_t *)t145) + 32));
                                                        void * t147 = gm_l0;
                                                        uint32_t t148 = GM_LD(uint32_t, ((uint8_t *)t147));
                                                        int64_t t149 = (int64_t)t148;
                                                        uint8_t t150 = ((t146 == t149));
                                                        if (!t150) {
                                                            goto gm_lb12;
                                                        }
                                                        gm_t9qkh0rsooc8d t151;
                                                        GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)65ULL));
                                                        gm_l1 = ((uint8_t)1);
                                                        goto gm_lb11;
                                                    }
gm_lb12:;
                                                }
gm_lb11:;
                                                void * t152 = gm_l8;
                                                gm_t9qkh0rsooc8d t153 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t152));
                                                uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&t153) + 0));
                                                uint8_t t155 = (uint8_t)((t154 == ((uint8_t)3ULL)));
                                                gm_t9qkh0rsooc8d t156;
                                                GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)3ULL));
                                                if (t155) {
                                                    F.ret = ((uint8_t)0);
                                                    goto gm_fret;
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 18, 9);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t157 = gm_l6;
                                    uint64_t t158 = (uint64_t)((uint64_t)t157 + (uint64_t)((uint64_t)1ULL));
                                    gm_l6 = t158;
                                }
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 17, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t159 = gm_l3;
                uint64_t t160 = (uint64_t)((uint64_t)t159 + (uint64_t)((uint64_t)1ULL));
                gm_l3 = t160;
            }
        }
gm_lb1:;
    }
    {
        uint8_t t161 = gm_l1;
        uint8_t t162 = (uint8_t)!t161;
        if (t162) {
            gm_l91 = ((uint8_t)1);
        } else {
            void * t163 = gm_l0;
            uint64_t t164 = GM_LD(uint64_t, ((((uint8_t *)t163) + 288) + 8));
            uint8_t t165 = (t164 > ((uint64_t)0ULL));
            gm_l91 = t165;
        }
        uint8_t t166 = gm_l91;
        if (t166) {
            gm_l90 = ((uint8_t)1);
        } else {
            void * t167 = gm_l0;
            uint32_t t168 = GM_LD(uint32_t, (((uint8_t *)t167) + 408));
            uint8_t t169 = (!(t168 == ((uint32_t)4294967295ULL)));
            gm_l90 = t169;
        }
        uint8_t t170 = gm_l90;
        if (t170) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t171 = gm_l0;
        void * t172 = GM_LD(void *, (((uint8_t *)t171) + 128));
        uint64_t t173 = GM_LD(uint64_t, ((((uint8_t *)t171) + 128) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t173)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t173, gm_srcdfduguk3l2aa, 26, 14);
        uint32_t t174 = GM_LD(uint32_t, (((uint8_t *)t172) + (uintptr_t)((uint64_t)0ULL) * 4));
        gm_l9 = t174;
        void * t175 = gm_l0;
        void * t176 = GM_LD(void *, (((uint8_t *)t175) + 88));
        uint64_t t177 = GM_LD(uint64_t, ((((uint8_t *)t175) + 88) + 8));
        uint32_t t178 = gm_l9;
        if ((uintptr_t)t178 >= (uintptr_t)(t177)) gm_trap_index((uintptr_t)t178, t177, gm_srcdfduguk3l2aa, 27, 8);
        uint64_t t179 = GM_LD(uint64_t, (((((uint8_t *)t176) + (uintptr_t)t178 * 88) + 40) + 8));
        uint8_t t180 = (t179 > ((uint64_t)0ULL));
        if (t180) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t181 = gm_l0;
        gm_b16_8 t182 = GM_LD(gm_b16_8, (((uint8_t *)t181) + 128));
        gm_l10 = t182;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t184 = gm_l11;
                uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t186 = (t184 < t185);
                if (!t186) {
                    goto gm_lb13;
                }
                {
                    void * t187 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t189 = gm_l11;
                    {
                        {
                            uint32_t t190 = GM_LD(uint32_t, (((uint8_t *)t187) + (uintptr_t)t189 * 4));
                            gm_l12 = t190;
                            uint32_t t191 = gm_l12;
                            uint32_t t192 = gm_l9;
                            uint8_t t193 = (!(t191 == t192));
                            if (t193) {
                                void * t194 = gm_l0;
                                void * t195 = GM_LD(void *, (((uint8_t *)t194) + 88));
                                uint64_t t196 = GM_LD(uint64_t, ((((uint8_t *)t194) + 88) + 8));
                                uint32_t t197 = gm_l12;
                                if ((uintptr_t)t197 >= (uintptr_t)(t196)) gm_trap_index((uintptr_t)t197, t196, gm_srcdfduguk3l2aa, 28, 53);
                                gm_b16_8 t198 = GM_LD(gm_b16_8, (((uint8_t *)t195) + (uintptr_t)t197 * 88));
                                gm_l13 = t198;
                                gm_l14 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t200 = gm_l14;
                                        uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                        uint8_t t202 = (t200 < t201);
                                        if (!t202) {
                                            goto gm_lb18;
                                        }
                                        {
                                            void * t203 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                            uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                            uint64_t t205 = gm_l14;
                                            {
                                                {
                                                    uint32_t t206 = GM_LD(uint32_t, (((uint8_t *)t203) + (uintptr_t)t205 * 4));
                                                    gm_l15 = t206;
                                                    void * t207 = gm_l0;
                                                    void * t208 = GM_LD(void *, (((uint8_t *)t207) + 8));
                                                    uint64_t t209 = GM_LD(uint64_t, ((((uint8_t *)t207) + 8) + 8));
                                                    uint32_t t210 = gm_l15;
                                                    if ((uintptr_t)t210 >= (uintptr_t)(t209)) gm_trap_index((uintptr_t)t210, t209, gm_srcdfduguk3l2aa, 28, 74);
                                                    gm_t9qkh0rsooc8d t211 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t208) + (uintptr_t)t210 * 40));
                                                    uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&t211) + 0));
                                                    uint8_t t213 = (uint8_t)((t212 == ((uint8_t)6ULL)));
                                                    gm_t9qkh0rsooc8d t214;
                                                    GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)6ULL));
                                                    if (t213) {
                                                        F.ret = ((uint8_t)0);
                                                        goto gm_fret;
                                                    }
                                                    goto gm_lb21;
                                                }
gm_lb22:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 28, 44);
                                            }
gm_lb21:;
                                        }
gm_lb20:;
                                        uint64_t t215 = gm_l14;
                                        uint64_t t216 = (uint64_t)((uint64_t)t215 + (uint64_t)((uint64_t)1ULL));
                                        gm_l14 = t216;
                                    }
                                }
gm_lb18:;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 28, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t217 = gm_l11;
                uint64_t t218 = (uint64_t)((uint64_t)t217 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t218;
            }
        }
gm_lb13:;
    }
    {
        void * t219 = gm_l0;
        uint64_t t220 = GM_LD(uint64_t, ((((uint8_t *)t219) + 8) + 8));
        gm_b16_8 t221 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t220, ((uint32_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kltovid0hhm)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t221;
        void * t222 = gm_l0;
        gm_b16_8 t223 = GM_LD(gm_b16_8, (((uint8_t *)t222) + 128));
        gm_l17 = t223;
        gm_l18 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t225 = gm_l18;
                uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint8_t t227 = (t225 < t226);
                if (!t227) {
                    goto gm_lb23;
                }
                {
                    void * t228 = GM_LD(void *, ((uint8_t *)&gm_l17));
                    uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint64_t t230 = gm_l18;
                    {
                        {
                            uint32_t t231 = GM_LD(uint32_t, (((uint8_t *)t228) + (uintptr_t)t230 * 4));
                            gm_l19 = t231;
                            void * t232 = gm_l0;
                            void * t233 = GM_LD(void *, (((uint8_t *)t232) + 88));
                            uint64_t t234 = GM_LD(uint64_t, ((((uint8_t *)t232) + 88) + 8));
                            uint32_t t235 = gm_l19;
                            if ((uintptr_t)t235 >= (uintptr_t)(t234)) gm_trap_index((uintptr_t)t235, t234, gm_srcdfduguk3l2aa, 30, 33);
                            gm_b16_8 t236 = GM_LD(gm_b16_8, (((uint8_t *)t233) + (uintptr_t)t235 * 88));
                            gm_l20 = t236;
                            gm_l21 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t238 = gm_l21;
                                    uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                    uint8_t t240 = (t238 < t239);
                                    if (!t240) {
                                        goto gm_lb28;
                                    }
                                    {
                                        void * t241 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                        uint64_t t242 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                        uint64_t t243 = gm_l21;
                                        {
                                            {
                                                uint32_t t244 = GM_LD(uint32_t, (((uint8_t *)t241) + (uintptr_t)t243 * 4));
                                                gm_l22 = t244;
                                                void * t245 = gm_l0;
                                                void * t246 = gm_l0;
                                                void * t247 = GM_LD(void *, (((uint8_t *)t246) + 8));
                                                uint64_t t248 = GM_LD(uint64_t, ((((uint8_t *)t246) + 8) + 8));
                                                uint32_t t249 = gm_l22;
                                                if ((uintptr_t)t249 >= (uintptr_t)(t248)) gm_trap_index((uintptr_t)t249, t248, gm_srcdfduguk3l2aa, 30, 72);
                                                void * t250 = (void *)(((uint8_t *)t247) + (uintptr_t)t249 * 40);
                                                gm_closure t251 = ((gm_closure){(void *)gm_f_fn_rhp5cfk, (void *)&F.h, cx});
                                                gm_f_for_each_operand_or5iqkt(t245, t250, t251);
                                                if (gm_unw.kind) {
                                                    goto gm_ll237;
                                                }
                                                goto gm_lb31;
                                            }
gm_lb32:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 30, 24);
                                        }
gm_lb31:;
                                    }
gm_lb30:;
                                    uint64_t t252 = gm_l21;
                                    uint64_t t253 = (uint64_t)((uint64_t)t252 + (uint64_t)((uint64_t)1ULL));
                                    gm_l21 = t253;
                                }
                            }
                            goto gm_ls254;
gm_ll237:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb28; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb30; }
                            }
                            goto gm_ll224;
gm_ls254:;
gm_lb28:;
                            goto gm_lb26;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 30, 5);
                    }
gm_lb26:;
                }
gm_lb25:;
                uint64_t t255 = gm_l18;
                uint64_t t256 = (uint64_t)((uint64_t)t255 + (uint64_t)((uint64_t)1ULL));
                gm_l18 = t256;
            }
        }
        goto gm_ls257;
gm_ll224:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb23; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb25; }
        }
        goto gm_lad;
gm_ls257:;
gm_lb23:;
    }
    {
        gm_trqfvmjtt4sij t258;
        gm_f_list_pvg93sg_sso7d0d((void *)&t258, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l23 = t258;
        gm_l24 = ((uint32_t)4294967295ULL);
        void * t259 = gm_l0;
        gm_b16_8 t260 = GM_LD(gm_b16_8, (((uint8_t *)t259) + 128));
        gm_l25 = t260;
        gm_l26 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t262 = gm_l26;
                uint64_t t263 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                uint8_t t264 = (t262 < t263);
                if (!t264) {
                    goto gm_lb33;
                }
                {
                    void * t265 = GM_LD(void *, ((uint8_t *)&gm_l25));
                    uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    uint64_t t267 = gm_l26;
                    {
                        {
                            uint32_t t268 = GM_LD(uint32_t, (((uint8_t *)t265) + (uintptr_t)t267 * 4));
                            gm_l27 = t268;
                            void * t269 = gm_l0;
                            uint32_t t270 = gm_l27;
                            gm_b16_8 t271 = F.l16;
                            gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&t271));
                            gm_f_tail_of_laf379o((void *)&gm_l92, t269, t270, t272);
                            uint8_t t273 = (uint8_t)((((uint8_t *)&gm_l92))[16] != 0);
                            if (t273) {
                                gm_thpdbp3q7rdrc t274 = GM_LD(gm_thpdbp3q7rdrc, ((uint8_t *)&gm_l92));
                                gm_l28 = t274;
                            } else {
                                goto gm_lb35;
                            }
                            uint32_t t275 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                            uint8_t t276 = (!(t275 == ((uint32_t)4294967295ULL)));
                            if (t276) {
                                {
                                    {
                                        uint32_t t277 = gm_l24;
                                        uint8_t t278 = (!(t277 == ((uint32_t)4294967295ULL)));
                                        if (!t278) {
                                            goto gm_lb39;
                                        }
                                        void * t279 = gm_l0;
                                        void * t280 = GM_LD(void *, (((uint8_t *)t279) + 8));
                                        uint64_t t281 = GM_LD(uint64_t, ((((uint8_t *)t279) + 8) + 8));
                                        uint32_t t282 = gm_l24;
                                        if ((uintptr_t)t282 >= (uintptr_t)(t281)) gm_trap_index((uintptr_t)t282, t281, gm_srcdfduguk3l2aa, 36, 36);
                                        gm_t9qkh0rsooc8d t283 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t280) + (uintptr_t)t282 * 40));
                                        void * t284 = gm_l0;
                                        void * t285 = GM_LD(void *, (((uint8_t *)t284) + 8));
                                        uint64_t t286 = GM_LD(uint64_t, ((((uint8_t *)t284) + 8) + 8));
                                        uint32_t t287 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                                        if ((uintptr_t)t287 >= (uintptr_t)(t286)) gm_trap_index((uintptr_t)t287, t286, gm_srcdfduguk3l2aa, 36, 57);
                                        gm_t9qkh0rsooc8d t288 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t285) + (uintptr_t)t287 * 40));
                                        uint8_t t289 = (!gm_eqskds3peaki(((uint8_t *)&t283), ((uint8_t *)&t288)));
                                        if (!t289) {
                                            goto gm_lb39;
                                        }
                                        goto gm_lb35;
                                    }
gm_lb39:;
                                }
gm_lb38:;
                                uint32_t t290 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                                gm_l24 = t290;
                            }
                            void * t291 = (void *)((uint8_t *)&F.l23);
                            gm_thpdbp3q7rdrc t292 = gm_l28;
                            gm_b0_1 t293 = gm_f_push_peh94vo_sso7d0d((void *)NULL, cx, NULL, t291, t292);
                            if (gm_unw.kind) {
                                goto gm_ll261;
                            }
                            goto gm_lb36;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 33, 5);
                    }
gm_lb36:;
                }
gm_lb35:;
                uint64_t t294 = gm_l26;
                uint64_t t295 = (uint64_t)((uint64_t)t294 + (uint64_t)((uint64_t)1ULL));
                gm_l26 = t295;
            }
        }
        goto gm_ls296;
gm_ll261:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb33; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb35; }
        }
        goto gm_lad;
gm_ls296:;
gm_lb33:;
    }
    {
        uint64_t t297 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
        uint8_t t298 = ((t297 == ((uint64_t)0ULL)));
        if (t298) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        uint32_t t299 = gm_l24;
        uint8_t t300 = (!(t299 == ((uint32_t)4294967295ULL)));
        if (t300) {
            void * t301 = gm_l0;
            gm_b16_8 t302 = GM_LD(gm_b16_8, (((uint8_t *)t301) + 128));
            gm_l29 = t302;
            gm_l30 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t304 = gm_l30;
                    uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                    uint8_t t306 = (t304 < t305);
                    if (!t306) {
                        goto gm_lb40;
                    }
                    {
                        void * t307 = GM_LD(void *, ((uint8_t *)&gm_l29));
                        uint64_t t308 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                        uint64_t t309 = gm_l30;
                        {
                            {
                                uint32_t t310 = GM_LD(uint32_t, (((uint8_t *)t307) + (uintptr_t)t309 * 4));
                                gm_l31 = t310;
                                void * t311 = gm_l0;
                                uint32_t t312 = gm_l31;
                                void * t313 = gm_f_terminator_vfgmu2g(t311, t312);
                                gm_l32 = t313;
                                {
                                    {
                                        void * t314 = gm_l32;
                                        gm_t9qkh0rsooc8d t315 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t314));
                                        uint8_t t316 = GM_LD(uint8_t, (((uint8_t *)&t315) + 0));
                                        uint8_t t317 = (uint8_t)((t316 == ((uint8_t)78ULL)));
                                        if (!t317) {
                                            goto gm_lb46;
                                        }
                                        void * t318 = gm_l32;
                                        uint32_t t319 = GM_LD(uint32_t, (((uint8_t *)t318) + 8));
                                        uint8_t t320 = ((t319 == ((uint32_t)4294967295ULL)));
                                        gm_t9qkh0rsooc8d t321;
                                        GM_ST(uint8_t, ((uint8_t *)&t321 + 0), ((uint8_t)78ULL));
                                        if (t320) {
                                            gm_l94 = ((uint8_t)1);
                                        } else {
                                            void * t322 = gm_l32;
                                            uint32_t t323 = GM_LD(uint32_t, (((uint8_t *)t322) + 12));
                                            uint8_t t324 = (!(t323 == ((uint32_t)4294967295ULL)));
                                            gm_l94 = t324;
                                        }
                                        uint8_t t325 = gm_l94;
                                        if (t325) {
                                            gm_l93 = ((uint8_t)1);
                                        } else {
                                            void * t326 = gm_l32;
                                            gm_t9qkh0rsooc8d t327 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t326) + 1));
                                            uint8_t t328 = GM_LD(uint8_t, (((uint8_t *)&t327) + 0));
                                            uint8_t t329 = (uint8_t)(!(t328 == ((uint8_t)7ULL)));
                                            gm_t9qkh0rsooc8d t330;
                                            GM_ST(uint8_t, ((uint8_t *)&t330 + 0), ((uint8_t)7ULL));
                                            gm_l93 = t329;
                                        }
                                        uint8_t t331 = gm_l93;
                                        if (!t331) {
                                            goto gm_lb46;
                                        }
                                        F.ret = ((uint8_t)0);
                                        goto gm_fret;
                                    }
gm_lb46:;
                                }
gm_lb45:;
                                goto gm_lb43;
                            }
gm_lb44:;
                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 44, 9);
                        }
gm_lb43:;
                    }
gm_lb42:;
                    uint64_t t332 = gm_l30;
                    uint64_t t333 = (uint64_t)((uint64_t)t332 + (uint64_t)((uint64_t)1ULL));
                    gm_l30 = t333;
                }
            }
gm_lb40:;
        }
        void * t334 = gm_l0;
        uint32_t t335 = gm_f_new_block_9e7d5je_sso7d0d((void *)NULL, cx, NULL, t334);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l33 = t335;
    }
    {
        void * t336 = gm_l0;
        void * t337 = (void *)(((uint8_t *)t336) + 128);
        uint32_t t338 = gm_l33;
        gm_b0_1 t339 = gm_f_insert_d2f3mei_sso7d0d((void *)NULL, cx, NULL, t337, ((uint64_t)1ULL), t338);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t340 = gm_l0;
        void * t341 = GM_LD(void *, (((uint8_t *)t340) + 88));
        uint64_t t342 = GM_LD(uint64_t, ((((uint8_t *)t340) + 88) + 8));
        uint32_t t343 = gm_l33;
        if ((uintptr_t)t343 >= (uintptr_t)(t342)) gm_trap_index((uintptr_t)t343, t342, gm_srcdfduguk3l2aa, 52, 5);
        void * t344 = gm_l0;
        void * t345 = GM_LD(void *, (((uint8_t *)t344) + 88));
        uint64_t t346 = GM_LD(uint64_t, ((((uint8_t *)t344) + 88) + 8));
        uint32_t t347 = gm_l9;
        if ((uintptr_t)t347 >= (uintptr_t)(t346)) gm_trap_index((uintptr_t)t347, t346, gm_srcdfduguk3l2aa, 52, 27);
        uint8_t t348 = GM_LD(uint8_t, ((((uint8_t *)t345) + (uintptr_t)t347 * 88) + 80));
        GM_ST(uint8_t, ((((uint8_t *)t341) + (uintptr_t)t343 * 88) + 80), t348);
        gm_trqfvmjtt4sij t349;
        gm_f_list_go2qg0b_sso7d0d((void *)&t349, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l34 = t349;
        gm_trqfvmjtt4sij t350;
        gm_f_list_go2qg0b_sso7d0d((void *)&t350, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l35 = t350;
        void * t351 = gm_l0;
        void * t352 = GM_LD(void *, (((uint8_t *)t351) + 88));
        uint64_t t353 = GM_LD(uint64_t, ((((uint8_t *)t351) + 88) + 8));
        uint32_t t354 = gm_l9;
        if ((uintptr_t)t354 >= (uintptr_t)(t353)) gm_trap_index((uintptr_t)t354, t353, gm_srcdfduguk3l2aa, 55, 14);
        gm_b16_8 t355 = GM_LD(gm_b16_8, (((uint8_t *)t352) + (uintptr_t)t354 * 88));
        gm_l36 = t355;
        gm_l37 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t357 = gm_l37;
                uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                uint8_t t359 = (t357 < t358);
                if (!t359) {
                    goto gm_lb47;
                }
                {
                    void * t360 = GM_LD(void *, ((uint8_t *)&gm_l36));
                    uint64_t t361 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                    uint64_t t362 = gm_l37;
                    {
                        {
                            uint32_t t363 = GM_LD(uint32_t, (((uint8_t *)t360) + (uintptr_t)t362 * 4));
                            gm_l38 = t363;
                            void * t364 = gm_l0;
                            void * t365 = GM_LD(void *, (((uint8_t *)t364) + 8));
                            uint64_t t366 = GM_LD(uint64_t, ((((uint8_t *)t364) + 8) + 8));
                            uint32_t t367 = gm_l38;
                            if ((uintptr_t)t367 >= (uintptr_t)(t366)) gm_trap_index((uintptr_t)t367, t366, gm_srcdfduguk3l2aa, 55, 39);
                            gm_t9qkh0rsooc8d t368 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t365) + (uintptr_t)t367 * 40));
                            uint8_t t369 = GM_LD(uint8_t, (((uint8_t *)&t368) + 0));
                            uint8_t t370 = (uint8_t)((t369 == ((uint8_t)6ULL)));
                            gm_t9qkh0rsooc8d t371;
                            GM_ST(uint8_t, ((uint8_t *)&t371 + 0), ((uint8_t)6ULL));
                            if (t370) {
                                void * t372 = (void *)((uint8_t *)&F.l34);
                                uint32_t t373 = gm_l38;
                                gm_b0_1 t374 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t372, t373);
                                if (gm_unw.kind) {
                                    goto gm_ll356;
                                }
                            } else {
                                void * t375 = (void *)((uint8_t *)&F.l35);
                                uint32_t t376 = gm_l38;
                                gm_b0_1 t377 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t375, t376);
                                if (gm_unw.kind) {
                                    goto gm_ll356;
                                }
                            }
                            goto gm_lb50;
                        }
gm_lb51:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 55, 5);
                    }
gm_lb50:;
                }
gm_lb49:;
                uint64_t t378 = gm_l37;
                uint64_t t379 = (uint64_t)((uint64_t)t378 + (uint64_t)((uint64_t)1ULL));
                gm_l37 = t379;
            }
        }
        goto gm_ls380;
gm_ll356:;
        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb47; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb49; }
        }
        goto gm_lad;
gm_ls380:;
gm_lb47:;
        uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
        uint64_t r382; bool o383 = __builtin_add_overflow(t381, ((uint64_t)1ULL), &r382);
        if (o383) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 56, 11);
        uint64_t t384 = r382;
        if (!((uint64_t)(t384) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcdfduguk3l2aa, 56, 10);
        uint32_t t385 = (uint32_t)t384;
        gm_l39 = t385;
    }
    {
        void * t386 = gm_l0;
        uint64_t t387 = GM_LD(uint64_t, ((((uint8_t *)t386) + 8) + 8));
        gm_b16_8 t388 = gm_f_make_fill_bqbf5rp_sso7d0d((void *)NULL, cx, NULL, t387, ((uint32_t)4294967295ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ko9lbnen6i8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l40 = t388;
        gm_trqfvmjtt4sij t389;
        gm_f_list_go2qg0b_sso7d0d((void *)&t389, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l41 = t389;
        gm_b16_8 t390 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
        gm_l42 = t390;
        gm_l43 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t392 = gm_l43;
                uint64_t t393 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                uint8_t t394 = (t392 < t393);
                if (!t394) {
                    goto gm_lb52;
                }
                {
                    void * t395 = GM_LD(void *, ((uint8_t *)&gm_l42));
                    uint64_t t396 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                    uint64_t t397 = gm_l43;
                    {
                        {
                            uint32_t t398 = GM_LD(uint32_t, (((uint8_t *)t395) + (uintptr_t)t397 * 4));
                            gm_l44 = t398;
                            {
                                void * t399 = gm_l0;
                                void * t400 = GM_LD(void *, (((uint8_t *)t399) + 8));
                                uint64_t t401 = GM_LD(uint64_t, ((((uint8_t *)t399) + 8) + 8));
                                uint32_t t402 = gm_l44;
                                if ((uintptr_t)t402 >= (uintptr_t)(t401)) gm_trap_index((uintptr_t)t402, t401, gm_srcdfduguk3l2aa, 60, 14);
                                memmove(((uint8_t *)&F.l45), (((uint8_t *)t400) + (uintptr_t)t402 * 40), 40);
                            }
                            void * t403 = gm_l0;
                            uint64_t t404 = GM_LD(uint64_t, ((((uint8_t *)t403) + 48) + 8));
                            if (!((uint64_t)(t404) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcdfduguk3l2aa, 61, 15);
                            uint32_t t405 = (uint32_t)t404;
                            gm_l46 = t405;
                            void * t406 = gm_l0;
                            void * t407 = (void *)(((uint8_t *)t406) + 48);
                            uint32_t t408 = gm_l44;
                            gm_b0_1 t409 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t407, t408);
                            if (gm_unw.kind) {
                                goto gm_ll391;
                            }
                            gm_b16_8 t410 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
                            gm_l47 = t410;
                            gm_l48 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t412 = gm_l48;
                                    uint64_t t413 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                    uint8_t t414 = (t412 < t413);
                                    if (!t414) {
                                        goto gm_lb57;
                                    }
                                    {
                                        void * t415 = GM_LD(void *, ((uint8_t *)&gm_l47));
                                        uint64_t t416 = GM_LD(uint64_t, (((uint8_t *)&gm_l47) + 8));
                                        uint64_t t417 = gm_l48;
                                        {
                                            {
                                                gm_thpdbp3q7rdrc t418 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)t415) + (uintptr_t)t417 * 16));
                                                gm_l49 = t418;
                                                void * t419 = gm_l0;
                                                void * t420 = (void *)(((uint8_t *)t419) + 48);
                                                void * t421 = gm_l0;
                                                void * t422 = GM_LD(void *, (((uint8_t *)t421) + 48));
                                                uint64_t t423 = GM_LD(uint64_t, ((((uint8_t *)t421) + 48) + 8));
                                                void * t424 = gm_l0;
                                                void * t425 = GM_LD(void *, (((uint8_t *)t424) + 8));
                                                uint64_t t426 = GM_LD(uint64_t, ((((uint8_t *)t424) + 8) + 8));
                                                uint32_t t427 = GM_LD(uint32_t, (((uint8_t *)&gm_l49) + 4));
                                                if ((uintptr_t)t427 >= (uintptr_t)(t426)) gm_trap_index((uintptr_t)t427, t426, gm_srcdfduguk3l2aa, 63, 45);
                                                uint32_t t428 = GM_LD(uint32_t, ((((uint8_t *)t425) + (uintptr_t)t427 * 40) + 20));
                                                uint32_t t429 = GM_LD(uint32_t, (((uint8_t *)&F.l45) + 20));
                                                uint32_t r430; bool o431 = __builtin_add_overflow(t428, t429, &r430);
                                                if (o431) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 63, 45);
                                                uint32_t t432 = r430;
                                                if ((uintptr_t)t432 >= (uintptr_t)(t423)) gm_trap_index((uintptr_t)t432, t423, gm_srcdfduguk3l2aa, 63, 38);
                                                uint32_t t433 = GM_LD(uint32_t, (((uint8_t *)t422) + (uintptr_t)t432 * 4));
                                                uint32_t t434 = (uint32_t)~((uint32_t)3758096384ULL);
                                                uint32_t t435 = (uint32_t)(t433 & t434);
                                                gm_b0_1 t436 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t420, t435);
                                                if (gm_unw.kind) {
                                                    goto gm_ll411;
                                                }
                                                goto gm_lb60;
                                            }
gm_lb61:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 63, 9);
                                        }
gm_lb60:;
                                    }
gm_lb59:;
                                    uint64_t t437 = gm_l48;
                                    uint64_t t438 = (uint64_t)((uint64_t)t437 + (uint64_t)((uint64_t)1ULL));
                                    gm_l48 = t438;
                                }
                            }
                            goto gm_ls439;
gm_ll411:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 10) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb57; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb59; }
                            }
                            goto gm_ll391;
gm_ls439:;
gm_lb57:;
                            {
                                void * t440 = gm_l0;
                                void * t441 = gm_l0;
                                uint32_t t442 = gm_l44;
                                gm_t9qkh0rsooc8d t443;
                                GM_ST(uint8_t, ((uint8_t *)&t443 + 0), ((uint8_t)7ULL));
                                gm_t9qkh0rsooc8d t444 = gm_f_phi_type_vjj049l(t441, t442);
                                gm_t9qkh0rsooc8d t445 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t446 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t447 = gm_l46;
                                uint32_t t448 = gm_l39;
                                gm_tv02ib90236ti t449;
                                GM_ST(uint8_t, (uint8_t *)&t449 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t449 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t449 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t449 + 0), t443);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t449 + 1), t444);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t449 + 2), t445);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t449 + 3), t446);
                                GM_ST(uint8_t, ((uint8_t *)&t449 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 20), t447);
                                GM_ST(uint32_t, ((uint8_t *)&t449 + 24), t448);
                                GM_ST(int64_t, ((uint8_t *)&t449 + 32), ((int64_t)0LL));
                                uint32_t t450 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t440, &t449);
                                if (gm_unw.kind) {
                                    goto gm_ll391;
                                }
                                gm_l50 = t450;
                            }
                            void * t451 = GM_LD(void *, ((uint8_t *)&F.l40));
                            uint64_t t452 = GM_LD(uint64_t, (((uint8_t *)&F.l40) + 8));
                            uint32_t t453 = gm_l44;
                            if ((uintptr_t)t453 >= (uintptr_t)(t452)) gm_trap_index((uintptr_t)t453, t452, gm_srcdfduguk3l2aa, 65, 9);
                            uint32_t t454 = gm_l50;
                            GM_ST(uint32_t, (((uint8_t *)t451) + (uintptr_t)t453 * 4), t454);
                            void * t455 = (void *)((uint8_t *)&F.l41);
                            uint32_t t456 = gm_l50;
                            gm_b0_1 t457 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t455, t456);
                            if (gm_unw.kind) {
                                goto gm_ll391;
                            }
                            goto gm_lb55;
                        }
gm_lb56:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 59, 5);
                    }
gm_lb55:;
                }
gm_lb54:;
                uint64_t t458 = gm_l43;
                uint64_t t459 = (uint64_t)((uint64_t)t458 + (uint64_t)((uint64_t)1ULL));
                gm_l43 = t459;
            }
        }
        goto gm_ls460;
gm_ll391:;
        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb52; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb54; }
        }
        goto gm_lad;
gm_ls460:;
gm_lb52:;
    }
    {
        gm_l51 = ((uint32_t)4294967295ULL);
        gm_l52 = ((uint32_t)4294967295ULL);
        uint32_t t461 = gm_l24;
        uint8_t t462 = (!(t461 == ((uint32_t)4294967295ULL)));
        if (t462) {
            {
                void * t463 = gm_l0;
                gm_t9qkh0rsooc8d t464 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                gm_t9qkh0rsooc8d t465 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                gm_t9qkh0rsooc8d t466 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                void * t467 = gm_l0;
                void * t468 = GM_LD(void *, (((uint8_t *)t467) + 8));
                uint64_t t469 = GM_LD(uint64_t, ((((uint8_t *)t467) + 8) + 8));
                uint32_t t470 = gm_l24;
                if ((uintptr_t)t470 >= (uintptr_t)(t469)) gm_trap_index((uintptr_t)t470, t469, gm_srcdfduguk3l2aa, 71, 57);
                gm_t9qkh0rsooc8d t471 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t468) + (uintptr_t)t470 * 40));
                gm_t9qkh0rsooc8d t472;
                GM_ST(uint8_t, ((uint8_t *)&t472 + 0), ((uint8_t)1ULL));
                int64_t t473 = gm_f_neutral_ukilf7c(t471);
                gm_tv02ib90236ti t474;
                GM_ST(uint8_t, (uint8_t *)&t474 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t474 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t474 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t474 + 0), t472);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t474 + 1), t464);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t474 + 2), t465);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t474 + 3), t466);
                GM_ST(uint8_t, ((uint8_t *)&t474 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 8), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 12), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 20), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t474 + 24), ((uint32_t)0ULL));
                GM_ST(int64_t, ((uint8_t *)&t474 + 32), t473);
                uint32_t t475 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t463, &t474);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l51 = t475;
            }
            void * t476 = (void *)((uint8_t *)&F.l34);
            uint32_t t477 = gm_l51;
            gm_b0_1 t478 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t476, t477);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t479 = gm_l0;
            uint64_t t480 = GM_LD(uint64_t, ((((uint8_t *)t479) + 48) + 8));
            if (!((uint64_t)(t480) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcdfduguk3l2aa, 73, 15);
            uint32_t t481 = (uint32_t)t480;
            gm_l53 = t481;
            void * t482 = gm_l0;
            void * t483 = (void *)(((uint8_t *)t482) + 48);
            uint32_t t484 = gm_l51;
            gm_b0_1 t485 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t483, t484);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t486 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
            gm_l54 = t486;
            gm_l55 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t488 = gm_l55;
                    uint64_t t489 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                    uint8_t t490 = (t488 < t489);
                    if (!t490) {
                        goto gm_lb62;
                    }
                    {
                        void * t491 = GM_LD(void *, ((uint8_t *)&gm_l54));
                        uint64_t t492 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                        uint64_t t493 = gm_l55;
                        {
                            {
                                void * t494 = gm_l0;
                                void * t495 = (void *)(((uint8_t *)t494) + 48);
                                gm_b0_1 t496 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t495, ((uint32_t)4294967295ULL));
                                if (gm_unw.kind) {
                                    goto gm_ll487;
                                }
                                goto gm_lb65;
                            }
gm_lb66:;
                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 75, 9);
                        }
gm_lb65:;
                    }
gm_lb64:;
                    uint64_t t497 = gm_l55;
                    uint64_t t498 = (uint64_t)((uint64_t)t497 + (uint64_t)((uint64_t)1ULL));
                    gm_l55 = t498;
                }
            }
            goto gm_ls499;
gm_ll487:;
            if (gm_unw.frame == &F.h && gm_unw.label == 11) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb62; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb64; }
            }
            goto gm_lad;
gm_ls499:;
gm_lb62:;
            {
                void * t500 = gm_l0;
                gm_t9qkh0rsooc8d t501 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                gm_t9qkh0rsooc8d t502 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                gm_t9qkh0rsooc8d t503 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                uint32_t t504 = gm_l53;
                uint32_t t505 = gm_l39;
                gm_t9qkh0rsooc8d t506;
                GM_ST(uint8_t, ((uint8_t *)&t506 + 0), ((uint8_t)7ULL));
                gm_tv02ib90236ti t507;
                GM_ST(uint8_t, (uint8_t *)&t507 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t507 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t507 + 28, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t507 + 0), t506);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t507 + 1), t501);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t507 + 2), t502);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t507 + 3), t503);
                GM_ST(uint8_t, ((uint8_t *)&t507 + 4), ((uint8_t)1ULL));
                GM_ST(uint32_t, ((uint8_t *)&t507 + 8), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t507 + 12), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t507 + 16), ((uint32_t)4294967295ULL));
                GM_ST(uint32_t, ((uint8_t *)&t507 + 20), t504);
                GM_ST(uint32_t, ((uint8_t *)&t507 + 24), t505);
                GM_ST(int64_t, ((uint8_t *)&t507 + 32), ((int64_t)0LL));
                uint32_t t508 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t500, &t507);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l52 = t508;
            }
            void * t509 = (void *)((uint8_t *)&F.l41);
            uint32_t t510 = gm_l52;
            gm_b0_1 t511 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t509, t510);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        void * t512 = (void *)((uint8_t *)&F.l34);
        void * t513 = gm_l0;
        gm_t9qkh0rsooc8d t514 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
        gm_t9qkh0rsooc8d t515 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
        gm_t9qkh0rsooc8d t516 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
        uint32_t t517 = gm_l33;
        gm_t9qkh0rsooc8d t518;
        GM_ST(uint8_t, ((uint8_t *)&t518 + 0), ((uint8_t)72ULL));
        gm_tv02ib90236ti t519;
        GM_ST(uint8_t, (uint8_t *)&t519 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t519 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t519 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t519 + 0), t518);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t519 + 1), t514);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t519 + 2), t515);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t519 + 3), t516);
        GM_ST(uint8_t, ((uint8_t *)&t519 + 4), ((uint8_t)1ULL));
        GM_ST(uint32_t, ((uint8_t *)&t519 + 8), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t519 + 12), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t519 + 16), ((uint32_t)4294967295ULL));
        GM_ST(uint32_t, ((uint8_t *)&t519 + 20), t517);
        GM_ST(uint32_t, ((uint8_t *)&t519 + 24), ((uint32_t)0ULL));
        GM_ST(int64_t, ((uint8_t *)&t519 + 32), ((int64_t)0LL));
        uint32_t t520 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t513, &t519);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t521 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t512, t520);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t522 = gm_l0;
        void * t523 = GM_LD(void *, (((uint8_t *)t522) + 88));
        uint64_t t524 = GM_LD(uint64_t, ((((uint8_t *)t522) + 88) + 8));
        uint32_t t525 = gm_l9;
        if ((uintptr_t)t525 >= (uintptr_t)(t524)) gm_trap_index((uintptr_t)t525, t524, gm_srcdfduguk3l2aa, 80, 5);
        memmove((((uint8_t *)t523) + (uintptr_t)t525 * 88), ((uint8_t *)&F.l34), 40);
        void * t526 = (void *)((uint8_t *)&F.l41);
        gm_b16_8 t527 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
        gm_b16_8 t528 = GM_LD(gm_b16_8, ((uint8_t *)&t527));
        gm_b0_1 t529 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t526, t528);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t530 = gm_l0;
        void * t531 = GM_LD(void *, (((uint8_t *)t530) + 88));
        uint64_t t532 = GM_LD(uint64_t, ((((uint8_t *)t530) + 88) + 8));
        uint32_t t533 = gm_l33;
        if ((uintptr_t)t533 >= (uintptr_t)(t532)) gm_trap_index((uintptr_t)t533, t532, gm_srcdfduguk3l2aa, 82, 5);
        memmove((((uint8_t *)t531) + (uintptr_t)t533 * 88), ((uint8_t *)&F.l41), 40);
        void * t534 = gm_l0;
        gm_b16_8 t535 = GM_LD(gm_b16_8, (((uint8_t *)t534) + 128));
        gm_l56 = t535;
        gm_l57 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t537 = gm_l57;
                uint64_t t538 = GM_LD(uint64_t, (((uint8_t *)&gm_l56) + 8));
                uint8_t t539 = (t537 < t538);
                if (!t539) {
                    goto gm_lb67;
                }
                {
                    void * t540 = GM_LD(void *, ((uint8_t *)&gm_l56));
                    uint64_t t541 = GM_LD(uint64_t, (((uint8_t *)&gm_l56) + 8));
                    uint64_t t542 = gm_l57;
                    {
                        {
                            uint32_t t543 = GM_LD(uint32_t, (((uint8_t *)t540) + (uintptr_t)t542 * 4));
                            gm_l58 = t543;
                            gm_l60 = ((uint64_t)0ULL);
                            void * t544 = gm_l0;
                            void * t545 = GM_LD(void *, (((uint8_t *)t544) + 88));
                            uint64_t t546 = GM_LD(uint64_t, ((((uint8_t *)t544) + 88) + 8));
                            uint32_t t547 = gm_l58;
                            if ((uintptr_t)t547 >= (uintptr_t)(t546)) gm_trap_index((uintptr_t)t547, t546, gm_srcdfduguk3l2aa, 84, 36);
                            uint64_t t548 = GM_LD(uint64_t, (((((uint8_t *)t545) + (uintptr_t)t547 * 88) + 40) + 8));
                            gm_l59 = t548;
                            {
                                for (;;) {
                                    uint64_t t550 = gm_l60;
                                    uint64_t t551 = gm_l59;
                                    uint8_t t552 = (t550 < t551);
                                    if (!t552) {
                                        goto gm_lb72;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t553 = gm_l60;
                                                gm_l61 = t553;
                                                void * t554 = gm_l0;
                                                void * t555 = GM_LD(void *, (((uint8_t *)t554) + 88));
                                                uint64_t t556 = GM_LD(uint64_t, ((((uint8_t *)t554) + 88) + 8));
                                                uint32_t t557 = gm_l58;
                                                if ((uintptr_t)t557 >= (uintptr_t)(t556)) gm_trap_index((uintptr_t)t557, t556, gm_srcdfduguk3l2aa, 84, 63);
                                                void * t558 = GM_LD(void *, ((((uint8_t *)t555) + (uintptr_t)t557 * 88) + 40));
                                                uint64_t t559 = GM_LD(uint64_t, (((((uint8_t *)t555) + (uintptr_t)t557 * 88) + 40) + 8));
                                                uint64_t t560 = gm_l61;
                                                if ((uintptr_t)t560 >= (uintptr_t)(t559)) gm_trap_index((uintptr_t)t560, t559, gm_srcdfduguk3l2aa, 84, 63);
                                                uint32_t t561 = GM_LD(uint32_t, (((uint8_t *)t558) + (uintptr_t)t560 * 4));
                                                uint32_t t562 = gm_l9;
                                                uint8_t t563 = ((t561 == t562));
                                                if (t563) {
                                                    void * t564 = gm_l0;
                                                    void * t565 = GM_LD(void *, (((uint8_t *)t564) + 88));
                                                    uint64_t t566 = GM_LD(uint64_t, ((((uint8_t *)t564) + 88) + 8));
                                                    uint32_t t567 = gm_l58;
                                                    if ((uintptr_t)t567 >= (uintptr_t)(t566)) gm_trap_index((uintptr_t)t567, t566, gm_srcdfduguk3l2aa, 84, 95);
                                                    void * t568 = GM_LD(void *, ((((uint8_t *)t565) + (uintptr_t)t567 * 88) + 40));
                                                    uint64_t t569 = GM_LD(uint64_t, (((((uint8_t *)t565) + (uintptr_t)t567 * 88) + 40) + 8));
                                                    uint64_t t570 = gm_l61;
                                                    if ((uintptr_t)t570 >= (uintptr_t)(t569)) gm_trap_index((uintptr_t)t570, t569, gm_srcdfduguk3l2aa, 84, 95);
                                                    uint32_t t571 = gm_l33;
                                                    GM_ST(uint32_t, (((uint8_t *)t568) + (uintptr_t)t570 * 4), t571);
                                                }
                                                goto gm_lb75;
                                            }
gm_lb76:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 84, 24);
                                        }
gm_lb75:;
                                    }
gm_lb74:;
                                    uint64_t t572 = gm_l60;
                                    uint64_t t573 = (uint64_t)((uint64_t)t572 + (uint64_t)((uint64_t)1ULL));
                                    gm_l60 = t573;
                                }
                            }
gm_lb72:;
                            goto gm_lb70;
                        }
gm_lb71:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 84, 5);
                    }
gm_lb70:;
                }
gm_lb69:;
                uint64_t t574 = gm_l57;
                uint64_t t575 = (uint64_t)((uint64_t)t574 + (uint64_t)((uint64_t)1ULL));
                gm_l57 = t575;
            }
        }
gm_lb67:;
    }
    {
        void * t576 = gm_l0;
        void * t577 = GM_LD(void *, (((uint8_t *)t576) + 88));
        uint64_t t578 = GM_LD(uint64_t, ((((uint8_t *)t576) + 88) + 8));
        uint32_t t579 = gm_l33;
        if ((uintptr_t)t579 >= (uintptr_t)(t578)) gm_trap_index((uintptr_t)t579, t578, gm_srcdfduguk3l2aa, 85, 5);
        void * t580 = (void *)((((uint8_t *)t577) + (uintptr_t)t579 * 88) + 40);
        uint32_t t581 = gm_l9;
        gm_b0_1 t582 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t580, t581);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t583 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
        gm_l62 = t583;
        gm_l63 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t585 = gm_l63;
                uint64_t t586 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                uint8_t t587 = (t585 < t586);
                if (!t587) {
                    goto gm_lb77;
                }
                {
                    void * t588 = GM_LD(void *, ((uint8_t *)&gm_l62));
                    uint64_t t589 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                    uint64_t t590 = gm_l63;
                    {
                        {
                            gm_thpdbp3q7rdrc t591 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)t588) + (uintptr_t)t590 * 16));
                            gm_l64 = t591;
                            void * t592 = gm_l0;
                            void * t593 = GM_LD(void *, (((uint8_t *)t592) + 88));
                            uint64_t t594 = GM_LD(uint64_t, ((((uint8_t *)t592) + 88) + 8));
                            uint32_t t595 = gm_l33;
                            if ((uintptr_t)t595 >= (uintptr_t)(t594)) gm_trap_index((uintptr_t)t595, t594, gm_srcdfduguk3l2aa, 86, 22);
                            void * t596 = (void *)((((uint8_t *)t593) + (uintptr_t)t595 * 88) + 40);
                            uint32_t t597 = GM_LD(uint32_t, ((uint8_t *)&gm_l64));
                            gm_b0_1 t598 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t596, t597);
                            if (gm_unw.kind) {
                                goto gm_ll584;
                            }
                            goto gm_lb80;
                        }
gm_lb81:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 86, 5);
                    }
gm_lb80:;
                }
gm_lb79:;
                uint64_t t599 = gm_l63;
                uint64_t t600 = (uint64_t)((uint64_t)t599 + (uint64_t)((uint64_t)1ULL));
                gm_l63 = t600;
            }
        }
        goto gm_ls601;
gm_ll584:;
        if (gm_unw.frame == &F.h && gm_unw.label == 14) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb77; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb79; }
        }
        goto gm_lad;
gm_ls601:;
gm_lb77:;
        uint32_t t602 = gm_l24;
        uint8_t t603 = (!(t602 == ((uint32_t)4294967295ULL)));
        if (t603) {
            void * t604 = gm_l0;
            gm_b16_8 t605 = GM_LD(gm_b16_8, (((uint8_t *)t604) + 128));
            gm_l65 = t605;
            gm_l66 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t607 = gm_l66;
                    uint64_t t608 = GM_LD(uint64_t, (((uint8_t *)&gm_l65) + 8));
                    uint8_t t609 = (t607 < t608);
                    if (!t609) {
                        goto gm_lb82;
                    }
                    {
                        void * t610 = GM_LD(void *, ((uint8_t *)&gm_l65));
                        uint64_t t611 = GM_LD(uint64_t, (((uint8_t *)&gm_l65) + 8));
                        uint64_t t612 = gm_l66;
                        {
                            {
                                uint32_t t613 = GM_LD(uint32_t, (((uint8_t *)t610) + (uintptr_t)t612 * 4));
                                gm_l67 = t613;
                                void * t614 = gm_l0;
                                uint32_t t615 = gm_l67;
                                void * t616 = gm_f_terminator_vfgmu2g(t614, t615);
                                gm_l68 = t616;
                                void * t617 = gm_l68;
                                gm_t9qkh0rsooc8d t618 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t617));
                                uint8_t t619 = GM_LD(uint8_t, (((uint8_t *)&t618) + 0));
                                uint8_t t620 = (uint8_t)(!(t619 == ((uint8_t)78ULL)));
                                gm_t9qkh0rsooc8d t621;
                                GM_ST(uint8_t, ((uint8_t *)&t621 + 0), ((uint8_t)78ULL));
                                if (t620) {
                                    goto gm_lb84;
                                }
                                void * t622 = gm_l68;
                                uint32_t t623 = GM_LD(uint32_t, (((uint8_t *)t622) + 8));
                                gm_l69 = t623;
                                void * t624 = gm_l0;
                                void * t625 = GM_LD(void *, (((uint8_t *)t624) + 88));
                                uint64_t t626 = GM_LD(uint64_t, ((((uint8_t *)t624) + 88) + 8));
                                uint32_t t627 = gm_l67;
                                if ((uintptr_t)t627 >= (uintptr_t)(t626)) gm_trap_index((uintptr_t)t627, t626, gm_srcdfduguk3l2aa, 93, 21);
                                void * t628 = (void *)(((uint8_t *)t625) + (uintptr_t)t627 * 88);
                                gm_t9805qtonbsag t629 = gm_f_pop_570g79n(t628);
                                gm_l95 = t629;
                                uint8_t t630 = (uint8_t)((((uint8_t *)&gm_l95))[4] != 0);
                                if (!t630) gm_trap("unwrap of null", gm_srcdfduguk3l2aa, 93, 21);
                                uint32_t t631 = GM_LD(uint32_t, ((uint8_t *)&gm_l95));
                                gm_l70 = t631;
                                void * t632 = gm_l0;
                                void * t633 = gm_l0;
                                void * t634 = GM_LD(void *, (((uint8_t *)t633) + 8));
                                uint64_t t635 = GM_LD(uint64_t, ((((uint8_t *)t633) + 8) + 8));
                                uint32_t t636 = gm_l24;
                                if ((uintptr_t)t636 >= (uintptr_t)(t635)) gm_trap_index((uintptr_t)t636, t635, gm_srcdfduguk3l2aa, 94, 38);
                                gm_t9qkh0rsooc8d t637 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t634) + (uintptr_t)t636 * 40));
                                gm_t9qkh0rsooc8d t638 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                gm_t9qkh0rsooc8d t639 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t640 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t641 = gm_l52;
                                uint32_t t642 = gm_l69;
                                gm_tv02ib90236ti t643;
                                GM_ST(uint8_t, (uint8_t *)&t643 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t643 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t643 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t643 + 0), t637);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t643 + 1), t638);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t643 + 2), t639);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t643 + 3), t640);
                                GM_ST(uint8_t, ((uint8_t *)&t643 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 8), t641);
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 12), t642);
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t643 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t643 + 32), ((int64_t)0LL));
                                uint32_t t644 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t632, &t643);
                                if (gm_unw.kind) {
                                    goto gm_ll606;
                                }
                                gm_l71 = t644;
                                void * t645 = gm_l0;
                                void * t646 = GM_LD(void *, (((uint8_t *)t645) + 88));
                                uint64_t t647 = GM_LD(uint64_t, ((((uint8_t *)t645) + 88) + 8));
                                uint32_t t648 = gm_l67;
                                if ((uintptr_t)t648 >= (uintptr_t)(t647)) gm_trap_index((uintptr_t)t648, t647, gm_srcdfduguk3l2aa, 95, 13);
                                void * t649 = (void *)(((uint8_t *)t646) + (uintptr_t)t648 * 88);
                                uint32_t t650 = gm_l71;
                                gm_b0_1 t651 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t649, t650);
                                if (gm_unw.kind) {
                                    goto gm_ll606;
                                }
                                void * t652 = gm_l0;
                                void * t653 = GM_LD(void *, (((uint8_t *)t652) + 88));
                                uint64_t t654 = GM_LD(uint64_t, ((((uint8_t *)t652) + 88) + 8));
                                uint32_t t655 = gm_l67;
                                if ((uintptr_t)t655 >= (uintptr_t)(t654)) gm_trap_index((uintptr_t)t655, t654, gm_srcdfduguk3l2aa, 96, 13);
                                void * t656 = (void *)(((uint8_t *)t653) + (uintptr_t)t655 * 88);
                                uint32_t t657 = gm_l70;
                                gm_b0_1 t658 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t656, t657);
                                if (gm_unw.kind) {
                                    goto gm_ll606;
                                }
                                void * t659 = gm_l0;
                                void * t660 = GM_LD(void *, (((uint8_t *)t659) + 8));
                                uint64_t t661 = GM_LD(uint64_t, ((((uint8_t *)t659) + 8) + 8));
                                uint32_t t662 = gm_l70;
                                if ((uintptr_t)t662 >= (uintptr_t)(t661)) gm_trap_index((uintptr_t)t662, t661, gm_srcdfduguk3l2aa, 97, 13);
                                uint32_t t663 = gm_l71;
                                GM_ST(uint32_t, ((((uint8_t *)t660) + (uintptr_t)t662 * 40) + 8), t663);
                                goto gm_lb85;
                            }
gm_lb86:;
                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 89, 9);
                        }
gm_lb85:;
                    }
gm_lb84:;
                    uint64_t t664 = gm_l66;
                    uint64_t t665 = (uint64_t)((uint64_t)t664 + (uint64_t)((uint64_t)1ULL));
                    gm_l66 = t665;
                }
            }
            goto gm_ls666;
gm_ll606:;
            if (gm_unw.frame == &F.h && gm_unw.label == 15) {
            if (gm_unw.kind == GM_BREAK) {
            gm_unw.kind = GM_NONE; goto gm_lb82; }
            if (gm_unw.kind == GM_CONTINUE) {
            gm_unw.kind = GM_NONE; goto gm_lb84; }
            }
            goto gm_lad;
gm_ls666:;
gm_lb82:;
        }
    }
    {
        gm_b16_8 t667 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
        gm_b16_8 t668 = GM_LD(gm_b16_8, ((uint8_t *)&t667));
        gm_l72 = t668;
        gm_l73 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t670 = gm_l73;
                uint64_t t671 = GM_LD(uint64_t, (((uint8_t *)&gm_l72) + 8));
                uint8_t t672 = (t670 < t671);
                if (!t672) {
                    goto gm_lb87;
                }
                {
                    uint64_t t673 = gm_l73;
                    void * t674 = GM_LD(void *, ((uint8_t *)&gm_l72));
                    uint64_t t675 = GM_LD(uint64_t, (((uint8_t *)&gm_l72) + 8));
                    uint64_t t676 = gm_l73;
                    gm_thpdbp3q7rdrc t677 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)t674) + (uintptr_t)t676 * 16));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l96 + 0), t673);
                    GM_ST(gm_thpdbp3q7rdrc, ((uint8_t *)&gm_l96 + 8), t677);
                    {
                        {
                            uint64_t t678 = GM_LD(uint64_t, ((uint8_t *)&gm_l96));
                            gm_l74 = t678;
                            gm_thpdbp3q7rdrc t679 = GM_LD(gm_thpdbp3q7rdrc, (((uint8_t *)&gm_l96) + 8));
                            gm_l75 = t679;
                            void * t680 = gm_l0;
                            void * t681 = GM_LD(void *, (((uint8_t *)t680) + 88));
                            uint64_t t682 = GM_LD(uint64_t, ((((uint8_t *)t680) + 88) + 8));
                            uint32_t t683 = GM_LD(uint32_t, ((uint8_t *)&gm_l75));
                            if ((uintptr_t)t683 >= (uintptr_t)(t682)) gm_trap_index((uintptr_t)t683, t682, gm_srcdfduguk3l2aa, 101, 16);
                            void * t684 = (void *)(((uint8_t *)t681) + (uintptr_t)t683 * 88);
                            gm_l76 = t684;
                            void * t685 = gm_l76;
                            gm_t9805qtonbsag t686 = gm_f_pop_570g79n(t685);
                            uint32_t t687 = gm_l24;
                            uint8_t t688 = (!(t687 == ((uint32_t)4294967295ULL)));
                            if (t688) {
                                uint32_t t689 = gm_l52;
                                gm_l77 = t689;
                                uint32_t t690 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 8));
                                uint8_t t691 = (!(t690 == ((uint32_t)4294967295ULL)));
                                if (t691) {
                                    {
                                        void * t692 = gm_l0;
                                        void * t693 = GM_LD(void *, (((uint8_t *)t692) + 8));
                                        uint64_t t694 = GM_LD(uint64_t, ((((uint8_t *)t692) + 8) + 8));
                                        uint32_t t695 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 8));
                                        if ((uintptr_t)t695 >= (uintptr_t)(t694)) gm_trap_index((uintptr_t)t695, t694, gm_srcdfduguk3l2aa, 106, 22);
                                        memmove(((uint8_t *)&F.l78), (((uint8_t *)t693) + (uintptr_t)t695 * 40), 40);
                                    }
                                    {
                                        void * t696 = gm_l0;
                                        gm_t9qkh0rsooc8d t697 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l78));
                                        gm_t9qkh0rsooc8d t698 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                        gm_t9qkh0rsooc8d t699 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                        gm_t9qkh0rsooc8d t700 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                        uint32_t t701 = gm_l52;
                                        uint32_t t702 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 12));
                                        uint32_t t703 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 12));
                                        uint8_t t704 = ((t703 == ((uint32_t)4294967295ULL)));
                                        if (t704) {
                                            int64_t t705 = GM_LD(int64_t, (((uint8_t *)&F.l78) + 32));
                                            gm_l97 = t705;
                                        } else {
                                            gm_l97 = ((int64_t)0LL);
                                        }
                                        int64_t t706 = gm_l97;
                                        gm_tv02ib90236ti t707;
                                        GM_ST(uint8_t, (uint8_t *)&t707 + 5, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t707 + 6, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t707 + 28, 0);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 0), t697);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 1), t698);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 2), t699);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t707 + 3), t700);
                                        GM_ST(uint8_t, ((uint8_t *)&t707 + 4), ((uint8_t)1ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 8), t701);
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 12), t702);
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 16), ((uint32_t)4294967295ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 20), ((uint32_t)0ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t707 + 24), ((uint32_t)0ULL));
                                        GM_ST(int64_t, ((uint8_t *)&t707 + 32), t706);
                                        uint32_t t708 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t696, &t707);
                                        if (gm_unw.kind) {
                                            goto gm_ll669;
                                        }
                                        gm_l77 = t708;
                                    }
                                    void * t709 = gm_l76;
                                    uint32_t t710 = gm_l77;
                                    gm_b0_1 t711 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t709, t710);
                                    if (gm_unw.kind) {
                                        goto gm_ll669;
                                    }
                                }
                                void * t712 = gm_l0;
                                void * t713 = GM_LD(void *, (((uint8_t *)t712) + 48));
                                uint64_t t714 = GM_LD(uint64_t, ((((uint8_t *)t712) + 48) + 8));
                                void * t715 = gm_l0;
                                void * t716 = GM_LD(void *, (((uint8_t *)t715) + 8));
                                uint64_t t717 = GM_LD(uint64_t, ((((uint8_t *)t715) + 8) + 8));
                                uint32_t t718 = gm_l52;
                                if ((uintptr_t)t718 >= (uintptr_t)(t717)) gm_trap_index((uintptr_t)t718, t717, gm_srcdfduguk3l2aa, 110, 20);
                                uint32_t t719 = GM_LD(uint32_t, ((((uint8_t *)t716) + (uintptr_t)t718 * 40) + 20));
                                uint64_t t720 = gm_l74;
                                uint64_t r721; bool o722 = __builtin_add_overflow(t720, ((uint64_t)1ULL), &r721);
                                if (o722) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 110, 39);
                                uint64_t t723 = r721;
                                if (!((uint64_t)(t723) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcdfduguk3l2aa, 110, 38);
                                uint32_t t724 = (uint32_t)t723;
                                uint32_t r725; bool o726 = __builtin_add_overflow(t719, t724, &r725);
                                if (o726) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 110, 20);
                                uint32_t t727 = r725;
                                if ((uintptr_t)t727 >= (uintptr_t)(t714)) gm_trap_index((uintptr_t)t727, t714, gm_srcdfduguk3l2aa, 110, 13);
                                uint32_t t728 = gm_l77;
                                GM_ST(uint32_t, (((uint8_t *)t713) + (uintptr_t)t727 * 4), t728);
                            }
                            {
                                void * t729 = gm_l76;
                                void * t730 = gm_l0;
                                gm_t9qkh0rsooc8d t731 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                gm_t9qkh0rsooc8d t732 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t733 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                uint32_t t734 = gm_l33;
                                gm_t9qkh0rsooc8d t735;
                                GM_ST(uint8_t, ((uint8_t *)&t735 + 0), ((uint8_t)72ULL));
                                gm_tv02ib90236ti t736;
                                GM_ST(uint8_t, (uint8_t *)&t736 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t736 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t736 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t736 + 0), t735);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t736 + 1), t731);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t736 + 2), t732);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t736 + 3), t733);
                                GM_ST(uint8_t, ((uint8_t *)&t736 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 20), t734);
                                GM_ST(uint32_t, ((uint8_t *)&t736 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t736 + 32), ((int64_t)0LL));
                                uint32_t t737 = gm_f_new_ins_0iqo16j_sso7d0d((void *)NULL, cx, NULL, t730, &t736);
                                if (gm_unw.kind) {
                                    goto gm_ll669;
                                }
                                gm_b0_1 t738 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t729, t737);
                                if (gm_unw.kind) {
                                    goto gm_ll669;
                                }
                            }
                            {
                                void * t739 = gm_l0;
                                void * t740 = GM_LD(void *, (((uint8_t *)t739) + 8));
                                uint64_t t741 = GM_LD(uint64_t, ((((uint8_t *)t739) + 8) + 8));
                                uint32_t t742 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 4));
                                if ((uintptr_t)t742 >= (uintptr_t)(t741)) gm_trap_index((uintptr_t)t742, t741, gm_srcdfduguk3l2aa, 114, 9);
                                gm_t9qkh0rsooc8d t743 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5));
                                gm_t9qkh0rsooc8d t744 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cg5k7kifjv5_2));
                                gm_t9qkh0rsooc8d t745 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cdeitfka372));
                                gm_t9qkh0rsooc8d t746;
                                GM_ST(uint8_t, ((uint8_t *)&t746 + 0), ((uint8_t)1ULL));
                                gm_tv02ib90236ti t747;
                                GM_ST(uint8_t, (uint8_t *)&t747 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t747 + 6, 0);
                                GM_ST(uint32_t, (uint8_t *)&t747 + 28, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t747 + 0), t746);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t747 + 1), t743);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t747 + 2), t744);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t747 + 3), t745);
                                GM_ST(uint8_t, ((uint8_t *)&t747 + 4), ((uint8_t)1ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 12), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 16), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 20), ((uint32_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t747 + 24), ((uint32_t)0ULL));
                                GM_ST(int64_t, ((uint8_t *)&t747 + 32), ((int64_t)0LL));
                                GM_ST(gm_tv02ib90236ti, (((uint8_t *)t740) + (uintptr_t)t742 * 40), t747);
                            }
                            goto gm_lb90;
                        }
gm_lb91:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 100, 5);
                    }
gm_lb90:;
                }
gm_lb89:;
                uint64_t t748 = gm_l73;
                uint64_t t749 = (uint64_t)((uint64_t)t748 + (uint64_t)((uint64_t)1ULL));
                gm_l73 = t749;
            }
        }
        goto gm_ls750;
gm_ll669:;
        if (gm_unw.frame == &F.h && gm_unw.label == 16) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb87; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb89; }
        }
        goto gm_lad;
gm_ls750:;
gm_lb87:;
    }
    {
        gm_closure t751 = ((gm_closure){(void *)gm_f_now_3avmp4t, (void *)&F.h, cx});
        gm_l79 = t751;
        void * t752 = gm_l0;
        gm_b16_8 t753 = GM_LD(gm_b16_8, (((uint8_t *)t752) + 128));
        gm_l80 = t753;
        gm_l81 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t755 = gm_l81;
                uint64_t t756 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                uint8_t t757 = (t755 < t756);
                if (!t757) {
                    goto gm_lb92;
                }
                {
                    void * t758 = GM_LD(void *, ((uint8_t *)&gm_l80));
                    uint64_t t759 = GM_LD(uint64_t, (((uint8_t *)&gm_l80) + 8));
                    uint64_t t760 = gm_l81;
                    {
                        {
                            uint32_t t761 = GM_LD(uint32_t, (((uint8_t *)t758) + (uintptr_t)t760 * 4));
                            gm_l82 = t761;
                            void * t762 = gm_l0;
                            void * t763 = GM_LD(void *, (((uint8_t *)t762) + 88));
                            uint64_t t764 = GM_LD(uint64_t, ((((uint8_t *)t762) + 88) + 8));
                            uint32_t t765 = gm_l82;
                            if ((uintptr_t)t765 >= (uintptr_t)(t764)) gm_trap_index((uintptr_t)t765, t764, gm_srcdfduguk3l2aa, 119, 18);
                            gm_b16_8 t766 = GM_LD(gm_b16_8, (((uint8_t *)t763) + (uintptr_t)t765 * 88));
                            gm_l83 = t766;
                            gm_l84 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t768 = gm_l84;
                                    uint64_t t769 = GM_LD(uint64_t, (((uint8_t *)&gm_l83) + 8));
                                    uint8_t t770 = (t768 < t769);
                                    if (!t770) {
                                        goto gm_lb97;
                                    }
                                    {
                                        void * t771 = GM_LD(void *, ((uint8_t *)&gm_l83));
                                        uint64_t t772 = GM_LD(uint64_t, (((uint8_t *)&gm_l83) + 8));
                                        uint64_t t773 = gm_l84;
                                        {
                                            {
                                                uint32_t t774 = GM_LD(uint32_t, (((uint8_t *)t771) + (uintptr_t)t773 * 4));
                                                gm_l85 = t774;
                                                void * t775 = gm_l0;
                                                void * t776 = GM_LD(void *, (((uint8_t *)t775) + 8));
                                                uint64_t t777 = GM_LD(uint64_t, ((((uint8_t *)t775) + 8) + 8));
                                                uint32_t t778 = gm_l85;
                                                if ((uintptr_t)t778 >= (uintptr_t)(t777)) gm_trap_index((uintptr_t)t778, t777, gm_srcdfduguk3l2aa, 120, 19);
                                                void * t779 = (void *)(((uint8_t *)t776) + (uintptr_t)t778 * 40);
                                                gm_l86 = t779;
                                                void * t780 = gm_l86;
                                                gm_closure t781 = gm_l79;
                                                void * t782 = gm_l86;
                                                uint32_t t783 = GM_LD(uint32_t, (((uint8_t *)t782) + 8));
                                                gm_closure t784 = t781;
                                                gm_node *ccx785 = t784.cx;
                                                void * t786 = t784.code;
                                                uint32_t t787;
                                                if (GM_PTR_TAGGED(t786)) {
                                                    t787 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t786))(t783);
                                                } else {
                                                    t787 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t786)(t784.env, ccx785, NULL, t783);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll767;
                                                }
                                                GM_ST(uint32_t, (((uint8_t *)t780) + 8), t787);
                                                void * t788 = gm_l86;
                                                gm_closure t789 = gm_l79;
                                                void * t790 = gm_l86;
                                                uint32_t t791 = GM_LD(uint32_t, (((uint8_t *)t790) + 12));
                                                gm_closure t792 = t789;
                                                gm_node *ccx793 = t792.cx;
                                                void * t794 = t792.code;
                                                uint32_t t795;
                                                if (GM_PTR_TAGGED(t794)) {
                                                    t795 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t794))(t791);
                                                } else {
                                                    t795 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t794)(t792.env, ccx793, NULL, t791);
                                                }
                                                if (gm_unw.kind) {
                                                    goto gm_ll767;
                                                }
                                                GM_ST(uint32_t, (((uint8_t *)t788) + 12), t795);
                                                void * t796 = gm_l86;
                                                gm_t9qkh0rsooc8d t797 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t796));
                                                uint8_t t798 = GM_LD(uint8_t, (((uint8_t *)&t797) + 0));
                                                uint8_t t799 = (uint8_t)(!(t798 == ((uint8_t)77ULL)));
                                                gm_t9qkh0rsooc8d t800;
                                                GM_ST(uint8_t, ((uint8_t *)&t800 + 0), ((uint8_t)77ULL));
                                                if (t799) {
                                                    void * t801 = gm_l86;
                                                    gm_closure t802 = gm_l79;
                                                    void * t803 = gm_l86;
                                                    uint32_t t804 = GM_LD(uint32_t, (((uint8_t *)t803) + 16));
                                                    gm_closure t805 = t802;
                                                    gm_node *ccx806 = t805.cx;
                                                    void * t807 = t805.code;
                                                    uint32_t t808;
                                                    if (GM_PTR_TAGGED(t807)) {
                                                        t808 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t807))(t804);
                                                    } else {
                                                        t808 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t807)(t805.env, ccx806, NULL, t804);
                                                    }
                                                    if (gm_unw.kind) {
                                                        goto gm_ll767;
                                                    }
                                                    GM_ST(uint32_t, (((uint8_t *)t801) + 16), t808);
                                                }
                                                void * t809 = gm_l86;
                                                gm_t9qkh0rsooc8d t810 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t809));
                                                uint8_t t811 = gm_f_has_args_f3uehb5(t810);
                                                uint8_t t812 = (uint8_t)!t811;
                                                if (t812) {
                                                    goto gm_lb99;
                                                }
                                                gm_l88 = ((uint32_t)0ULL);
                                                void * t813 = gm_l86;
                                                uint32_t t814 = GM_LD(uint32_t, (((uint8_t *)t813) + 24));
                                                gm_l87 = t814;
                                                {
                                                    for (;;) {
                                                        uint32_t t816 = gm_l88;
                                                        uint32_t t817 = gm_l87;
                                                        uint8_t t818 = (t816 < t817);
                                                        if (!t818) {
                                                            goto gm_lb102;
                                                        }
                                                        {
                                                            {
                                                                {
                                                                    uint32_t t819 = gm_l88;
                                                                    gm_l89 = t819;
                                                                    {
                                                                        {
                                                                            uint32_t t820 = gm_l82;
                                                                            uint32_t t821 = gm_l33;
                                                                            uint8_t t822 = ((t820 == t821));
                                                                            if (!t822) {
                                                                                goto gm_lb108;
                                                                            }
                                                                            uint32_t t823 = gm_l89;
                                                                            uint8_t t824 = ((t823 == ((uint32_t)0ULL)));
                                                                            if (!t824) {
                                                                                goto gm_lb108;
                                                                            }
                                                                            void * t825 = gm_l86;
                                                                            gm_t9qkh0rsooc8d t826 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t825));
                                                                            uint8_t t827 = GM_LD(uint8_t, (((uint8_t *)&t826) + 0));
                                                                            uint8_t t828 = (uint8_t)((t827 == ((uint8_t)7ULL)));
                                                                            if (!t828) {
                                                                                goto gm_lb108;
                                                                            }
                                                                            goto gm_lb104;
                                                                        }
gm_lb108:;
                                                                    }
gm_lb107:;
                                                                    void * t829 = gm_l0;
                                                                    void * t830 = GM_LD(void *, (((uint8_t *)t829) + 48));
                                                                    uint64_t t831 = GM_LD(uint64_t, ((((uint8_t *)t829) + 48) + 8));
                                                                    void * t832 = gm_l86;
                                                                    uint32_t t833 = GM_LD(uint32_t, (((uint8_t *)t832) + 20));
                                                                    uint32_t t834 = gm_l89;
                                                                    uint32_t r835; bool o836 = __builtin_add_overflow(t833, t834, &r835);
                                                                    if (o836) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 128, 24);
                                                                    uint32_t t837 = r835;
                                                                    if ((uintptr_t)t837 >= (uintptr_t)(t831)) gm_trap_index((uintptr_t)t837, t831, gm_srcdfduguk3l2aa, 128, 17);
                                                                    gm_closure t838 = gm_l79;
                                                                    void * t839 = gm_l0;
                                                                    void * t840 = GM_LD(void *, (((uint8_t *)t839) + 48));
                                                                    uint64_t t841 = GM_LD(uint64_t, ((((uint8_t *)t839) + 48) + 8));
                                                                    void * t842 = gm_l86;
                                                                    uint32_t t843 = GM_LD(uint32_t, (((uint8_t *)t842) + 20));
                                                                    uint32_t t844 = gm_l89;
                                                                    uint32_t r845; bool o846 = __builtin_add_overflow(t843, t844, &r845);
                                                                    if (o846) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 128, 46);
                                                                    uint32_t t847 = r845;
                                                                    if ((uintptr_t)t847 >= (uintptr_t)(t841)) gm_trap_index((uintptr_t)t847, t841, gm_srcdfduguk3l2aa, 128, 39);
                                                                    uint32_t t848 = GM_LD(uint32_t, (((uint8_t *)t840) + (uintptr_t)t847 * 4));
                                                                    gm_closure t849 = t838;
                                                                    gm_node *ccx850 = t849.cx;
                                                                    void * t851 = t849.code;
                                                                    uint32_t t852;
                                                                    if (GM_PTR_TAGGED(t851)) {
                                                                        t852 = ((uint32_t (*)(uint32_t))GM_PTR_UNTAG(t851))(t848);
                                                                    } else {
                                                                        t852 = ((uint32_t (*)(void *, gm_node *, gm_node *, uint32_t))t851)(t849.env, ccx850, NULL, t848);
                                                                    }
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll815;
                                                                    }
                                                                    GM_ST(uint32_t, (((uint8_t *)t830) + (uintptr_t)t837 * 4), t852);
                                                                    goto gm_lb105;
                                                                }
gm_lb106:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 125, 13);
                                                            }
gm_lb105:;
                                                        }
gm_lb104:;
                                                        uint32_t t853 = gm_l88;
                                                        uint32_t t854 = (uint32_t)((uint32_t)t853 + (uint32_t)((uint32_t)1ULL));
                                                        gm_l88 = t854;
                                                    }
                                                }
                                                goto gm_ls855;
gm_ll815:;
                                                if (gm_unw.frame == &F.h && gm_unw.label == 19) {
                                                if (gm_unw.kind == GM_BREAK) {
                                                gm_unw.kind = GM_NONE; goto gm_lb102; }
                                                if (gm_unw.kind == GM_CONTINUE) {
                                                gm_unw.kind = GM_NONE; goto gm_lb104; }
                                                }
                                                goto gm_ll767;
gm_ls855:;
gm_lb102:;
                                                goto gm_lb100;
                                            }
gm_lb101:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 119, 9);
                                        }
gm_lb100:;
                                    }
gm_lb99:;
                                    uint64_t t856 = gm_l84;
                                    uint64_t t857 = (uint64_t)((uint64_t)t856 + (uint64_t)((uint64_t)1ULL));
                                    gm_l84 = t857;
                                }
                            }
                            goto gm_ls858;
gm_ll767:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 18) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb97; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb99; }
                            }
                            goto gm_ll754;
gm_ls858:;
gm_lb97:;
                            goto gm_lb95;
                        }
gm_lb96:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 118, 5);
                    }
gm_lb95:;
                }
gm_lb94:;
                uint64_t t859 = gm_l81;
                uint64_t t860 = (uint64_t)((uint64_t)t859 + (uint64_t)((uint64_t)1ULL));
                gm_l81 = t860;
            }
        }
        goto gm_ls861;
gm_ll754:;
        if (gm_unw.frame == &F.h && gm_unw.label == 17) {
        if (gm_unw.kind == GM_BREAK) {
        gm_unw.kind = GM_NONE; goto gm_lb92; }
        if (gm_unw.kind == GM_CONTINUE) {
        gm_unw.kind = GM_NONE; goto gm_lb94; }
        }
        goto gm_lad;
gm_ls861:;
gm_lb92:;
    }
    {
        void * t862 = gm_l0;
        gm_b0_1 t863 = gm_f_update_preds_3o2akde_sso7d0d((void *)NULL, cx, NULL, t862);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)1);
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
extern __attribute__((aligned(4))) int64_t gm_f_neutral_ukilf7c(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) uint32_t gm_f_now_3avmp4t(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_now_3avmp4t F;
    uint32_t gm_l0; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 139u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t gm_l1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint32_t t2 = gm_l0;
    uint8_t t3 = ((t2 == ((uint32_t)4294967295ULL)));
    if (t3) {
        gm_l3 = ((uint8_t)1);
    } else {
        uint32_t t4 = gm_l0;
        uint32_t t5 = (uint32_t)~((uint32_t)3758096384ULL);
        uint32_t t6 = (uint32_t)(t4 & t5);
        uint64_t t7 = (uint64_t)t6;
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_loop_tail_calls_vtgmj1v *)((&F.h)->up))->l40) + 8));
        uint8_t t9 = (t7 >= t8);
        gm_l3 = t9;
    }
    uint8_t t10 = gm_l3;
    if (t10) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_loop_tail_calls_vtgmj1v *)((&F.h)->up))->l40));
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_loop_tail_calls_vtgmj1v *)((&F.h)->up))->l40) + 8));
        uint32_t t13 = gm_l0;
        uint32_t t14 = (uint32_t)~((uint32_t)3758096384ULL);
        uint32_t t15 = (uint32_t)(t13 & t14);
        if ((uintptr_t)t15 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t15, t12, gm_srcdfduguk3l2aa, 117, 86);
        uint32_t t16 = GM_LD(uint32_t, (((uint8_t *)t11) + (uintptr_t)t15 * 4));
        uint8_t t17 = ((t16 == ((uint32_t)4294967295ULL)));
        gm_l2 = t17;
    }
    uint8_t t18 = gm_l2;
    if (t18) {
        uint32_t t19 = gm_l0;
        gm_l1 = t19;
    } else {
        void * t20 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_loop_tail_calls_vtgmj1v *)((&F.h)->up))->l40));
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_loop_tail_calls_vtgmj1v *)((&F.h)->up))->l40) + 8));
        uint32_t t22 = gm_l0;
        uint32_t t23 = (uint32_t)~((uint32_t)3758096384ULL);
        uint32_t t24 = (uint32_t)(t22 & t23);
        if ((uintptr_t)t24 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t24, t21, gm_srcdfduguk3l2aa, 117, 125);
        uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)t20) + (uintptr_t)t24 * 4));
        uint32_t t26 = gm_l0;
        uint32_t t27 = (uint32_t)(t26 & ((uint32_t)3758096384ULL));
        uint32_t t28 = (uint32_t)(t25 | t27);
        gm_l1 = t28;
    }
    uint32_t t29 = gm_l1;
    F.ret = t29;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_tail_of_laf379o(void *gm_out, void * a0, uint32_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tail_of_laf379o F;
    void * gm_l0; /* f */
    uint32_t gm_l1; /* b */
    gm_b16_8 gm_l2; /* uses */
    gm_b16_8 gm_l3; /* xs */
    void * gm_l4; /* j */
    void * gm_l5; /* r */
    uint32_t gm_l6; /* v */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* x */
    void * gm_l10; /* i */
    uint64_t gm_l11; /* k */
    void * gm_l12; /* i */
    uint32_t gm_l13; /* call */
    void * gm_l14; /* i */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint32_t gm_l17; /* x */
    void * gm_l18; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 1509u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    gm_trphdlptjo4b3 gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint32_t gm_l29;
    {
        void * t23 = gm_l0;
        void * t24 = GM_LD(void *, (((uint8_t *)t23) + 88));
        uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 88) + 8));
        uint32_t t26 = gm_l1;
        if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srcdfduguk3l2aa, 145, 11);
        gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t24) + (uintptr_t)t26 * 88));
        gm_l3 = t27;
        void * t28 = gm_l0;
        uint32_t t29 = gm_l1;
        void * t30 = gm_f_terminator_vfgmu2g(t28, t29);
        gm_l4 = t30;
        void * t31 = gm_l4;
        gm_l5 = t31;
        gm_l6 = ((uint32_t)4294967295ULL);
        void * t32 = gm_l4;
        gm_t9qkh0rsooc8d t33 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t32));
        uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&t33) + 0));
        uint8_t t35 = (uint8_t)((t34 == ((uint8_t)72ULL)));
        gm_t9qkh0rsooc8d t36;
        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)72ULL));
        if (t35) {
            void * t37 = gm_l0;
            void * t38 = gm_l4;
            uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)t38) + 20));
            void * t40 = gm_f_terminator_vfgmu2g(t37, t39);
            gm_l5 = t40;
            void * t41 = gm_l5;
            gm_t9qkh0rsooc8d t42 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t41));
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&t42) + 0));
            uint8_t t44 = (uint8_t)(!(t43 == ((uint8_t)78ULL)));
            gm_t9qkh0rsooc8d t45;
            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)78ULL));
            if (t44) {
                memset(&(*(gm_trphdlptjo4b3 *)gm_out), 0, sizeof (*(gm_trphdlptjo4b3 *)gm_out));
                goto gm_fdone;
            }
            void * t46 = gm_l5;
            uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)t46) + 8));
            gm_l6 = t47;
            void * t48 = gm_l0;
            void * t49 = GM_LD(void *, (((uint8_t *)t48) + 88));
            uint64_t t50 = GM_LD(uint64_t, ((((uint8_t *)t48) + 88) + 8));
            void * t51 = gm_l4;
            uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t51) + 20));
            if ((uintptr_t)t52 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t52, t50, gm_srcdfduguk3l2aa, 154, 18);
            gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)t49) + (uintptr_t)t52 * 88));
            gm_l7 = t53;
            gm_l8 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t54 = gm_l8;
                    uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint8_t t56 = (t54 < t55);
                    if (!t56) {
                        goto gm_lb1;
                    }
                    {
                        void * t57 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t59 = gm_l8;
                        {
                            {
                                uint32_t t60 = GM_LD(uint32_t, (((uint8_t *)t57) + (uintptr_t)t59 * 4));
                                gm_l9 = t60;
                                void * t61 = gm_l0;
                                void * t62 = GM_LD(void *, (((uint8_t *)t61) + 8));
                                uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t61) + 8) + 8));
                                uint32_t t64 = gm_l9;
                                if ((uintptr_t)t64 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t64, t63, gm_srcdfduguk3l2aa, 155, 19);
                                void * t65 = (void *)(((uint8_t *)t62) + (uintptr_t)t64 * 40);
                                gm_l10 = t65;
                                {
                                    {
                                        uint32_t t66 = gm_l9;
                                        void * t67 = gm_l5;
                                        uint32_t t68 = GM_LD(uint32_t, (((uint8_t *)t67) + 8));
                                        uint8_t t69 = (!(t66 == t68));
                                        if (!t69) {
                                            goto gm_lb7;
                                        }
                                        void * t70 = gm_l10;
                                        gm_t9qkh0rsooc8d t71 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t70));
                                        gm_t9qkh0rsooc8d t72;
                                        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)78ULL));
                                        gm_t9qkh0rsooc8d t73;
                                        GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)71ULL));
                                        gm_t0am46iohlpol t74;
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t74 + 0), t72);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t74 + 1), t73);
                                        uint8_t t75 = 0;
                                        if (gm_eqskds3peaki(((uint8_t *)&t74) + 0, ((uint8_t *)&t71))) t75 = 1;
                                        if (gm_eqskds3peaki(((uint8_t *)&t74) + 1, ((uint8_t *)&t71))) t75 = 1;
                                        uint8_t t76 = (uint8_t)(!t75);
                                        if (!t76) {
                                            goto gm_lb7;
                                        }
                                        memset(&(*(gm_trphdlptjo4b3 *)gm_out), 0, sizeof (*(gm_trphdlptjo4b3 *)gm_out));
                                        goto gm_fdone;
                                    }
gm_lb7:;
                                }
gm_lb6:;
                                uint32_t t77 = gm_l9;
                                void * t78 = gm_l5;
                                uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)t78) + 8));
                                uint8_t t80 = ((t77 == t79));
                                if (t80) {
                                    void * t81 = gm_l10;
                                    gm_t9qkh0rsooc8d t82 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t81));
                                    uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&t82) + 0));
                                    uint8_t t84 = (uint8_t)(!(t83 == ((uint8_t)7ULL)));
                                    gm_t9qkh0rsooc8d t85;
                                    GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)7ULL));
                                    if (t84) {
                                        memset(&(*(gm_trphdlptjo4b3 *)gm_out), 0, sizeof (*(gm_trphdlptjo4b3 *)gm_out));
                                        goto gm_fdone;
                                    }
                                    void * t86 = gm_l0;
                                    void * t87 = GM_LD(void *, (((uint8_t *)t86) + 48));
                                    uint64_t t88 = GM_LD(uint64_t, ((((uint8_t *)t86) + 48) + 8));
                                    void * t89 = gm_l10;
                                    uint32_t t90 = GM_LD(uint32_t, (((uint8_t *)t89) + 20));
                                    void * t91 = gm_l0;
                                    void * t92 = GM_LD(void *, (((uint8_t *)t91) + 88));
                                    uint64_t t93 = GM_LD(uint64_t, ((((uint8_t *)t91) + 88) + 8));
                                    void * t94 = gm_l4;
                                    uint32_t t95 = GM_LD(uint32_t, (((uint8_t *)t94) + 20));
                                    if ((uintptr_t)t95 >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)t95, t93, gm_srcdfduguk3l2aa, 159, 35);
                                    gm_b16_8 t96 = GM_LD(gm_b16_8, ((((uint8_t *)t92) + (uintptr_t)t95 * 88) + 40));
                                    gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&t96));
                                    uint32_t t98 = gm_l1;
                                    gm_tf5srh4mp4b3i t99 = gm_f_index_of_41b084m(t97, t98);
                                    gm_l19 = t99;
                                    uint8_t t100 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
                                    if (!t100) gm_trap("unwrap of null", gm_srcdfduguk3l2aa, 159, 35);
                                    uint64_t t101 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                                    if (!((uint64_t)(t101) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcdfduguk3l2aa, 159, 34);
                                    uint32_t t102 = (uint32_t)t101;
                                    uint32_t r103; bool o104 = __builtin_add_overflow(t90, t102, &r103);
                                    if (o104) gm_trap("integer overflow in `+`", gm_srcdfduguk3l2aa, 159, 28);
                                    uint32_t t105 = r103;
                                    if ((uintptr_t)t105 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t105, t88, gm_srcdfduguk3l2aa, 159, 21);
                                    uint32_t t106 = GM_LD(uint32_t, (((uint8_t *)t87) + (uintptr_t)t105 * 4));
                                    gm_l6 = t106;
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 154, 9);
                        }
gm_lb4:;
                    }
gm_lb3:;
                    uint64_t t107 = gm_l8;
                    uint64_t t108 = (uint64_t)((uint64_t)t107 + (uint64_t)((uint64_t)1ULL));
                    gm_l8 = t108;
                }
            }
gm_lb1:;
        } else {
            void * t109 = gm_l4;
            gm_t9qkh0rsooc8d t110 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t109));
            uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&t110) + 0));
            uint8_t t112 = (uint8_t)((t111 == ((uint8_t)78ULL)));
            gm_t9qkh0rsooc8d t113;
            GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)78ULL));
            if (t112) {
                void * t114 = gm_l4;
                uint32_t t115 = GM_LD(uint32_t, (((uint8_t *)t114) + 8));
                gm_l6 = t115;
            } else {
                memset(&(*(gm_trphdlptjo4b3 *)gm_out), 0, sizeof (*(gm_trphdlptjo4b3 *)gm_out));
                goto gm_fdone;
            }
        }
    }
    {
        void * t116 = gm_l5;
        gm_t9qkh0rsooc8d t117 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t116));
        uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&t117) + 0));
        uint8_t t119 = (uint8_t)(!(t118 == ((uint8_t)78ULL)));
        gm_t9qkh0rsooc8d t120;
        GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)78ULL));
        if (t119) {
            gm_l21 = ((uint8_t)1);
        } else {
            void * t121 = gm_l5;
            uint32_t t122 = GM_LD(uint32_t, (((uint8_t *)t121) + 12));
            uint8_t t123 = (!(t122 == ((uint32_t)4294967295ULL)));
            gm_l21 = t123;
        }
        uint8_t t124 = gm_l21;
        if (t124) {
            gm_l20 = ((uint8_t)1);
        } else {
            void * t125 = gm_l5;
            uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)t125) + 16));
            uint8_t t127 = (!(t126 == ((uint32_t)4294967295ULL)));
            gm_l20 = t127;
        }
        uint8_t t128 = gm_l20;
        if (t128) {
            memset(&(*(gm_trphdlptjo4b3 *)gm_out), 0, sizeof (*(gm_trphdlptjo4b3 *)gm_out));
            goto gm_fdone;
        }
        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t x132 = t129;
        uint64_t r130 = (uint64_t)(x132 - ((uint64_t)1ULL)); bool o131 = r130 > x132;
        if (o131) gm_trap("integer overflow in `-`", gm_srcdfduguk3l2aa, 165, 10);
        uint64_t t133 = r130;
        gm_l11 = t133;
        {
            for (;;) {
                uint64_t t134 = gm_l11;
                uint8_t t135 = (t134 > ((uint64_t)0ULL));
                if (!t135) {
                    goto gm_lb8;
                }
                {
                    uint64_t t136 = gm_l11;
                    uint64_t x139 = t136;
                    uint64_t r137 = (uint64_t)(x139 - ((uint64_t)1ULL)); bool o138 = r137 > x139;
                    if (o138) gm_trap("integer overflow in `-`", gm_srcdfduguk3l2aa, 167, 9);
                    uint64_t t140 = r137;
                    gm_l11 = t140;
                    void * t141 = gm_l0;
                    void * t142 = GM_LD(void *, (((uint8_t *)t141) + 8));
                    uint64_t t143 = GM_LD(uint64_t, ((((uint8_t *)t141) + 8) + 8));
                    void * t144 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t146 = gm_l11;
                    if ((uintptr_t)t146 >= (uintptr_t)(t145)) gm_trap_index((uintptr_t)t146, t145, gm_srcdfduguk3l2aa, 168, 21);
                    uint32_t t147 = GM_LD(uint32_t, (((uint8_t *)t144) + (uintptr_t)t146 * 4));
                    if ((uintptr_t)t147 >= (uintptr_t)(t143)) gm_trap_index((uintptr_t)t147, t143, gm_srcdfduguk3l2aa, 168, 15);
                    void * t148 = (void *)(((uint8_t *)t142) + (uintptr_t)t147 * 40);
                    gm_l12 = t148;
                    void * t149 = gm_l12;
                    gm_t9qkh0rsooc8d t150 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t149));
                    uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)&t150) + 0));
                    uint8_t t152 = (uint8_t)((t151 == ((uint8_t)65ULL)));
                    gm_t9qkh0rsooc8d t153;
                    GM_ST(uint8_t, ((uint8_t *)&t153 + 0), ((uint8_t)65ULL));
                    if (t152) {
                        goto gm_lb8;
                    }
                    {
                        {
                            void * t154 = gm_l12;
                            gm_t9qkh0rsooc8d t155 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t154));
                            uint8_t t156 = gm_f_is_pure_ik3hok8(t155);
                            uint8_t t157 = (uint8_t)!t156;
                            if (!t157) {
                                goto gm_lb12;
                            }
                            void * t158 = gm_l12;
                            gm_t9qkh0rsooc8d t159 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t158));
                            uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&t159) + 0));
                            uint8_t t161 = (uint8_t)(!(t160 == ((uint8_t)71ULL)));
                            if (!t161) {
                                goto gm_lb12;
                            }
                            gm_t9qkh0rsooc8d t162;
                            GM_ST(uint8_t, ((uint8_t *)&t162 + 0), ((uint8_t)71ULL));
                            memset(&(*(gm_trphdlptjo4b3 *)gm_out), 0, sizeof (*(gm_trphdlptjo4b3 *)gm_out));
                            goto gm_fdone;
                        }
gm_lb12:;
                    }
gm_lb11:;
                }
gm_lb10:;
            }
        }
gm_lb8:;
    }
    {
        void * t163 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t165 = gm_l11;
        if ((uintptr_t)t165 >= (uintptr_t)(t164)) gm_trap_index((uintptr_t)t165, t164, gm_srcdfduguk3l2aa, 172, 13);
        uint32_t t166 = GM_LD(uint32_t, (((uint8_t *)t163) + (uintptr_t)t165 * 4));
        gm_l13 = t166;
        void * t167 = gm_l0;
        void * t168 = GM_LD(void *, (((uint8_t *)t167) + 8));
        uint64_t t169 = GM_LD(uint64_t, ((((uint8_t *)t167) + 8) + 8));
        uint32_t t170 = gm_l13;
        if ((uintptr_t)t170 >= (uintptr_t)(t169)) gm_trap_index((uintptr_t)t170, t169, gm_srcdfduguk3l2aa, 173, 11);
        void * t171 = (void *)(((uint8_t *)t168) + (uintptr_t)t170 * 40);
        gm_l14 = t171;
        void * t172 = gm_l14;
        gm_t9qkh0rsooc8d t173 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t172));
        uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&t173) + 0));
        uint8_t t175 = (uint8_t)(!(t174 == ((uint8_t)65ULL)));
        gm_t9qkh0rsooc8d t176;
        GM_ST(uint8_t, ((uint8_t *)&t176 + 0), ((uint8_t)65ULL));
        if (t175) {
            gm_l25 = ((uint8_t)1);
        } else {
            void * t177 = gm_l14;
            uint32_t t178 = GM_LD(uint32_t, (((uint8_t *)t177) + 8));
            uint8_t t179 = (!(t178 == ((uint32_t)4294967295ULL)));
            gm_l25 = t179;
        }
        uint8_t t180 = gm_l25;
        if (t180) {
            gm_l24 = ((uint8_t)1);
        } else {
            void * t181 = gm_l14;
            uint32_t t182 = GM_LD(uint32_t, (((uint8_t *)t181) + 12));
            uint8_t t183 = (!(t182 == ((uint32_t)4294967295ULL)));
            gm_l24 = t183;
        }
        uint8_t t184 = gm_l24;
        if (t184) {
            gm_l23 = ((uint8_t)1);
        } else {
            void * t185 = gm_l14;
            int64_t t186 = GM_LD(int64_t, (((uint8_t *)t185) + 32));
            void * t187 = gm_l0;
            uint32_t t188 = GM_LD(uint32_t, ((uint8_t *)t187));
            int64_t t189 = (int64_t)t188;
            uint8_t t190 = (!(t186 == t189));
            gm_l23 = t190;
        }
        uint8_t t191 = gm_l23;
        if (t191) {
            gm_l22 = ((uint8_t)1);
        } else {
            void * t192 = gm_l14;
            uint32_t t193 = GM_LD(uint32_t, (((uint8_t *)t192) + 24));
            uint64_t t194 = (uint64_t)t193;
            void * t195 = gm_l0;
            uint64_t t196 = GM_LD(uint64_t, ((((uint8_t *)t195) + 248) + 8));
            uint8_t t197 = (!(t194 == t196));
            gm_l22 = t197;
        }
        uint8_t t198 = gm_l22;
        if (t198) {
            memset(&(*(gm_trphdlptjo4b3 *)gm_out), 0, sizeof (*(gm_trphdlptjo4b3 *)gm_out));
            goto gm_fdone;
        }
        void * t199 = gm_l0;
        void * t200 = gm_l14;
        gm_b16_8 t201 = gm_f_args_of_c1jph0l(t199, t200);
        gm_l15 = t201;
        gm_l16 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t202 = gm_l16;
                uint64_t t203 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint8_t t204 = (t202 < t203);
                if (!t204) {
                    goto gm_lb13;
                }
                {
                    void * t205 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t206 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint64_t t207 = gm_l16;
                    {
                        {
                            uint32_t t208 = GM_LD(uint32_t, (((uint8_t *)t205) + (uintptr_t)t207 * 4));
                            gm_l17 = t208;
                            uint32_t t209 = gm_l17;
                            uint8_t t210 = ((t209 == ((uint32_t)4294967295ULL)));
                            if (t210) {
                                memset(&(*(gm_trphdlptjo4b3 *)gm_out), 0, sizeof (*(gm_trphdlptjo4b3 *)gm_out));
                                goto gm_fdone;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdfduguk3l2aa, 175, 5);
                    }
gm_lb16:;
                }
gm_lb15:;
                uint64_t t211 = gm_l16;
                uint64_t t212 = (uint64_t)((uint64_t)t211 + (uint64_t)((uint64_t)1ULL));
                gm_l16 = t212;
            }
        }
gm_lb13:;
    }
    {
        uint32_t t213 = gm_l6;
        uint8_t t214 = ((t213 == ((uint32_t)4294967295ULL)));
        if (t214) {
            {
                {
                    void * t215 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint32_t t217 = gm_l13;
                    if ((uintptr_t)t217 >= (uintptr_t)(t216)) gm_trap_index((uintptr_t)t217, t216, gm_srcdfduguk3l2aa, 176, 30);
                    uint32_t t218 = GM_LD(uint32_t, (((uint8_t *)t215) + (uintptr_t)t217 * 4));
                    uint8_t t219 = ((t218 == ((uint32_t)0ULL)));
                    if (!t219) {
                        goto gm_lb19;
                    }
                    void * t220 = gm_l5;
                    uint32_t t221 = GM_LD(uint32_t, (((uint8_t *)t220) + 8));
                    uint8_t t222 = ((t221 == ((uint32_t)4294967295ULL)));
                    if (!t222) {
                        goto gm_lb19;
                    }
                    uint32_t t223 = gm_l1;
                    uint32_t t224 = gm_l13;
                    gm_thpdbp3q7rdrc t225;
                    GM_ST(uint32_t, ((uint8_t *)&t225 + 0), t223);
                    GM_ST(uint32_t, ((uint8_t *)&t225 + 4), t224);
                    GM_ST(uint32_t, ((uint8_t *)&t225 + 8), ((uint32_t)4294967295ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t225 + 12), ((uint32_t)4294967295ULL));
                    GM_ST(uint8_t, (uint8_t *)&gm_l26 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l26 + 18, 0);
                    GM_ST(gm_thpdbp3q7rdrc, ((uint8_t *)&gm_l26), t225);
                    ((uint8_t *)&gm_l26)[16] = 1;
                    goto gm_lb18;
                }
gm_lb19:;
                memset(&gm_l26, 0, sizeof gm_l26);
            }
gm_lb18:;
            memmove(gm_out, ((uint8_t *)&gm_l26), 20);
            goto gm_fdone;
        }
        void * t226 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t227 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint32_t t228 = gm_l13;
        if ((uintptr_t)t228 >= (uintptr_t)(t227)) gm_trap_index((uintptr_t)t228, t227, gm_srcdfduguk3l2aa, 177, 8);
        uint32_t t229 = GM_LD(uint32_t, (((uint8_t *)t226) + (uintptr_t)t228 * 4));
        uint8_t t230 = (!(t229 == ((uint32_t)1ULL)));
        if (t230) {
            memset(&(*(gm_trphdlptjo4b3 *)gm_out), 0, sizeof (*(gm_trphdlptjo4b3 *)gm_out));
            goto gm_fdone;
        }
        uint32_t t231 = gm_l6;
        uint32_t t232 = gm_l13;
        uint8_t t233 = ((t231 == t232));
        if (t233) {
            uint32_t t234 = gm_l1;
            uint32_t t235 = gm_l13;
            gm_thpdbp3q7rdrc t236;
            GM_ST(uint32_t, ((uint8_t *)&t236 + 0), t234);
            GM_ST(uint32_t, ((uint8_t *)&t236 + 4), t235);
            GM_ST(uint32_t, ((uint8_t *)&t236 + 8), ((uint32_t)4294967295ULL));
            GM_ST(uint32_t, ((uint8_t *)&t236 + 12), ((uint32_t)4294967295ULL));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_trphdlptjo4b3 *)gm_out) + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_trphdlptjo4b3 *)gm_out) + 18, 0);
            GM_ST(gm_thpdbp3q7rdrc, ((uint8_t *)&(*(gm_trphdlptjo4b3 *)gm_out)), t236);
            ((uint8_t *)&(*(gm_trphdlptjo4b3 *)gm_out))[16] = 1;
            goto gm_fdone;
        }
        void * t237 = gm_l0;
        void * t238 = GM_LD(void *, (((uint8_t *)t237) + 8));
        uint64_t t239 = GM_LD(uint64_t, ((((uint8_t *)t237) + 8) + 8));
        uint32_t t240 = gm_l6;
        if ((uintptr_t)t240 >= (uintptr_t)(t239)) gm_trap_index((uintptr_t)t240, t239, gm_srcdfduguk3l2aa, 179, 11);
        void * t241 = (void *)(((uint8_t *)t238) + (uintptr_t)t240 * 40);
        gm_l18 = t241;
        void * t242 = gm_l18;
        gm_t9qkh0rsooc8d t243 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t242));
        gm_t9qkh0rsooc8d t244;
        GM_ST(uint8_t, ((uint8_t *)&t244 + 0), ((uint8_t)9ULL));
        gm_t9qkh0rsooc8d t245;
        GM_ST(uint8_t, ((uint8_t *)&t245 + 0), ((uint8_t)11ULL));
        gm_t9qkh0rsooc8d t246;
        GM_ST(uint8_t, ((uint8_t *)&t246 + 0), ((uint8_t)12ULL));
        gm_t9qkh0rsooc8d t247;
        GM_ST(uint8_t, ((uint8_t *)&t247 + 0), ((uint8_t)13ULL));
        gm_t9qkh0rsooc8d t248;
        GM_ST(uint8_t, ((uint8_t *)&t248 + 0), ((uint8_t)14ULL));
        gm_t724v60om7sh5 t249;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t249 + 0), t244);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t249 + 1), t245);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t249 + 2), t246);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t249 + 3), t247);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t249 + 4), t248);
        uint8_t t250 = 0;
        if (gm_eqskds3peaki(((uint8_t *)&t249) + 0, ((uint8_t *)&t243))) t250 = 1;
        if (gm_eqskds3peaki(((uint8_t *)&t249) + 1, ((uint8_t *)&t243))) t250 = 1;
        if (gm_eqskds3peaki(((uint8_t *)&t249) + 2, ((uint8_t *)&t243))) t250 = 1;
        if (gm_eqskds3peaki(((uint8_t *)&t249) + 3, ((uint8_t *)&t243))) t250 = 1;
        if (gm_eqskds3peaki(((uint8_t *)&t249) + 4, ((uint8_t *)&t243))) t250 = 1;
        uint8_t t251 = (uint8_t)(!t250);
        if (t251) {
            gm_l28 = ((uint8_t)1);
        } else {
            void * t252 = gm_l18;
            gm_t9qkh0rsooc8d t253 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t252) + 1));
            uint8_t t254 = GM_LD(uint8_t, (((uint8_t *)&t253) + 0));
            uint8_t t255 = (uint8_t)(!(t254 == ((uint8_t)7ULL)));
            gm_t9qkh0rsooc8d t256;
            GM_ST(uint8_t, ((uint8_t *)&t256 + 0), ((uint8_t)7ULL));
            gm_l28 = t255;
        }
    }
    {
        uint8_t t257 = gm_l28;
        if (t257) {
            gm_l27 = ((uint8_t)1);
        } else {
            void * t258 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint32_t t260 = gm_l6;
            if ((uintptr_t)t260 >= (uintptr_t)(t259)) gm_trap_index((uintptr_t)t260, t259, gm_srcdfduguk3l2aa, 180, 73);
            uint32_t t261 = GM_LD(uint32_t, (((uint8_t *)t258) + (uintptr_t)t260 * 4));
            uint8_t t262 = (!(t261 == ((uint32_t)1ULL)));
            gm_l27 = t262;
        }
        uint8_t t263 = gm_l27;
        if (t263) {
            memset(&(*(gm_trphdlptjo4b3 *)gm_out), 0, sizeof (*(gm_trphdlptjo4b3 *)gm_out));
            goto gm_fdone;
        }
        {
            {
                void * t264 = gm_l18;
                uint32_t t265 = GM_LD(uint32_t, (((uint8_t *)t264) + 8));
                uint32_t t266 = gm_l13;
                uint8_t t267 = (!(t265 == t266));
                if (!t267) {
                    goto gm_lb21;
                }
                void * t268 = gm_l18;
                uint32_t t269 = GM_LD(uint32_t, (((uint8_t *)t268) + 12));
                uint32_t t270 = gm_l13;
                uint8_t t271 = (!(t269 == t270));
                if (!t271) {
                    goto gm_lb21;
                }
                memset(&(*(gm_trphdlptjo4b3 *)gm_out), 0, sizeof (*(gm_trphdlptjo4b3 *)gm_out));
                goto gm_fdone;
            }
gm_lb21:;
        }
gm_lb20:;
        uint32_t t272 = gm_l1;
        uint32_t t273 = gm_l13;
        uint32_t t274 = gm_l6;
        void * t275 = gm_l18;
        uint32_t t276 = GM_LD(uint32_t, (((uint8_t *)t275) + 8));
        uint32_t t277 = gm_l13;
        uint8_t t278 = ((t276 == t277));
        if (t278) {
            void * t279 = gm_l18;
            uint32_t t280 = GM_LD(uint32_t, (((uint8_t *)t279) + 12));
            gm_l29 = t280;
        } else {
            void * t281 = gm_l18;
            uint32_t t282 = GM_LD(uint32_t, (((uint8_t *)t281) + 8));
            gm_l29 = t282;
        }
        uint32_t t283 = gm_l29;
        gm_thpdbp3q7rdrc t284;
        GM_ST(uint32_t, ((uint8_t *)&t284 + 0), t272);
        GM_ST(uint32_t, ((uint8_t *)&t284 + 4), t273);
        GM_ST(uint32_t, ((uint8_t *)&t284 + 8), t274);
        GM_ST(uint32_t, ((uint8_t *)&t284 + 12), t283);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_trphdlptjo4b3 *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_trphdlptjo4b3 *)gm_out) + 18, 0);
        GM_ST(gm_thpdbp3q7rdrc, ((uint8_t *)&(*(gm_trphdlptjo4b3 *)gm_out)), t284);
        ((uint8_t *)&(*(gm_trphdlptjo4b3 *)gm_out))[16] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_trphdlptjo4b3 gm_f_tail_of_laf379o_c(void * a0, uint32_t a1, gm_b16_8 a2) { gm_trphdlptjo4b3 gm_r; gm_f_tail_of_laf379o(&gm_r, a0, a1, a2); return gm_r; }
