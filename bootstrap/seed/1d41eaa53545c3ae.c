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
typedef struct gm_cs32e03j420uj1 { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_cs32e03j420uj1;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint8_t a[40]; } gm_t6kvj62qe5fp2;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { float f0; } gm_tdqbns26udv5e;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { double f0; } gm_tidu2er0d7h95;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint16_t f0; } gm_tu0pangbbaeec;
_Static_assert(sizeof(gm_cs32e03j420uj1) == 24 && _Alignof(gm_cs32e03j420uj1) == 8 && offsetof(gm_cs32e03j420uj1, f0) == 0 && offsetof(gm_cs32e03j420uj1, f1) == 8 && offsetof(gm_cs32e03j420uj1, f2) == 16 && offsetof(gm_cs32e03j420uj1, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t6kvj62qe5fp2) == 40 && _Alignof(gm_t6kvj62qe5fp2) == 1 && offsetof(gm_t6kvj62qe5fp2, a) == 0, "layout of `[40]u8`");
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tdqbns26udv5e) == 4 && _Alignof(gm_tdqbns26udv5e) == 4 && offsetof(gm_tdqbns26udv5e, f0) == 0, "layout of `(f32,)`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
_Static_assert(sizeof(gm_tidu2er0d7h95) == 8 && _Alignof(gm_tidu2er0d7h95) == 8 && offsetof(gm_tidu2er0d7h95, f0) == 0, "layout of `(f64,)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_t88rcucg1b7uk a[2]; } gm_tqsk8dt6ib3qq;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_tu0pangbbaeec) == 2 && _Alignof(gm_tu0pangbbaeec) == 2 && offsetof(gm_tu0pangbbaeec, f0) == 0, "layout of `(u16,)`");
typedef struct { gm_b16_8 f0; uint16_t f1; uint8_t pe[6]; } gm_tvaas22dl64e0;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { uint64_t f0; gm_tiilmfd16v3fc f1; } gm_t4f5fr60fo50r;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tqsk8dt6ib3qq) == 8 && _Alignof(gm_tqsk8dt6ib3qq) == 4 && offsetof(gm_tqsk8dt6ib3qq, a) == 0, "layout of `[2]Ty`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tvaas22dl64e0) == 24 && _Alignof(gm_tvaas22dl64e0) == 8 && offsetof(gm_tvaas22dl64e0, f0) == 0 && offsetof(gm_tvaas22dl64e0, f1) == 16, "layout of `(string, u16)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4f5fr60fo50r) == 32 && _Alignof(gm_t4f5fr60fo50r) == 8 && offsetof(gm_t4f5fr60fo50r, f0) == 0 && offsetof(gm_t4f5fr60fo50r, f1) == 8, "layout of `(usize, EffectRef)`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; gm_t428ue2u3hf5g v1; } f1; } gm_toa2vhe3l4hfr;
typedef struct { uint64_t f0; gm_toa2vhe3l4hfr f1; } gm_tdr8bh2bm3fc8;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_toa2vhe3l4hfr) == 40 && _Alignof(gm_toa2vhe3l4hfr) == 8 && offsetof(gm_toa2vhe3l4hfr, f0) == 0 && offsetof(gm_toa2vhe3l4hfr, f1) == 8, "layout of `GenericArg`");
_Static_assert(sizeof(gm_tdr8bh2bm3fc8) == 48 && _Alignof(gm_tdr8bh2bm3fc8) == 8 && offsetof(gm_tdr8bh2bm3fc8, f0) == 0 && offsetof(gm_tdr8bh2bm3fc8, f1) == 8, "layout of `(usize, GenericArg)`");
struct gm_fr_adt_name_h7mjik7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_args_881ap90 {
    gm_frame h;
    gm_toa2vhe3l4hfr l6; /* a */
    gm_b0_1 ret;
};
struct gm_fr_components_dvsj2j9 {
    gm_frame h;
    gm_tddtjfggdat0d l25; /* sig */
    gm_tddtjfggdat0d l26; /* sig */
    gm_b0_1 ret;
};
struct gm_fr_computed_text_cgahd4q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_effect_name_prpp0ip {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_effect_ref_6sjtehp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_effects_mg3vf2a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_e5gmhe7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gu67n99 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_is_empty_set_3vntabf {
    gm_frame h;
    gm_toa2vhe3l4hfr l1; /* a */
    uint8_t ret;
};
struct gm_fr_is_unit_n83ttnb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_fr74f0n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_param_name_rbnop5l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_parse_exponent_4uekfcv {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_show_effects_vieja9u {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_show_ref_aqt1t7c {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_sig_uguln8a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_template_9o92cvv {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_ty_vka2r8h {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_0f0dp07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_2q6gmep {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_8gmb252 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_debug_string_pns0400 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_e9824eu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_float_literal_b8f27pc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_float_text_pvnkvij {
    gm_frame h;
    gm_trqfvmjtt4sij l7; /* digits */
    gm_b0_1 ret;
};
struct gm_fr_write_g9nufph {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_int_lq1ktof {
    gm_frame h;
    gm_t6kvj62qe5fp2 l8; /* digits */
    gm_b0_1 ret;
};
struct gm_fr_write_kki8q0t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_m28h1lv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_n5e95le {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_u50pgu2 {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_adt_name_h7mjik7(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_args_881ap90(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_args_881ap90_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_args_881ap90_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_components_dvsj2j9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_components_dvsj2j9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_components_dvsj2j9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_computed_text_cgahd4q(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_name_prpp0ip(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effects_mg3vf2a(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effects_mg3vf2a_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effects_mg3vf2a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_4mujj14(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_4mujj14_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_4mujj14_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6dvr333(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6dvr333_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6dvr333_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e5gmhe7(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e5gmhe7_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e5gmhe7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gu67n99(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gu67n99_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gu67n99_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0);
__attribute__((aligned(4))) void gm_f_get_cb417nh(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_hdeg351(gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_empty_set_3vntabf(void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_empty_set_3vntabf_c(void * a0, gm_toa2vhe3l4hfr a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_key_fr74f0n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_key_fr74f0n_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_key_fr74f0n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_len_op_symbol_2qoiciu(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_name_rbnop5l(void * a0, uint32_t a1);
__attribute__((aligned(4))) int64_t gm_f_parse_exponent_4uekfcv(gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) gm_cs32e03j420uj1 gm_f_printer_h7jigd7_c(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_effects_vieja9u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_effects_vieja9u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_uguln8a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_uguln8a_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_uguln8a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint32_t gm_f_template_9o92cvv(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_0f0dp07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tu0pangbbaeec a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_0f0dp07_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tu0pangbbaeec a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_0f0dp07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tu0pangbbaeec a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_2jdd77g(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_2jdd77g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_2jdd77g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2q6gmep(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2q6gmep_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2q6gmep_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_8gmb252(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_8gmb252_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_8gmb252_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_debug_string_pns0400(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_debug_string_pns0400_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_debug_string_pns0400_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_e9824eu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_e9824eu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_e9824eu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_float_literal_b8f27pc(void *env, gm_node *cx, gm_node *inst, double a0, uint16_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_float_literal_b8f27pc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, double a0, uint16_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_float_literal_b8f27pc_sso7d0d(void *env, gm_node *cx, gm_node *inst, double a0, uint16_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_float_text_pvnkvij(void *env, gm_node *cx, gm_node *inst, double a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_float_text_pvnkvij_s8bq5vr(void *env, gm_node *cx, gm_node *inst, double a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_float_text_pvnkvij_sso7d0d(void *env, gm_node *cx, gm_node *inst, double a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g9nufph(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g9nufph_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g9nufph_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hqo1u7h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hqo1u7h_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hqo1u7h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_int_lq1ktof(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_int_lq1ktof_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_int_lq1ktof_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_kfkm5rj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tu0pangbbaeec a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_kfkm5rj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tu0pangbbaeec a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_kfkm5rj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tu0pangbbaeec a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kki8q0t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kki8q0t_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kki8q0t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_m28h1lv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_m28h1lv_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_m28h1lv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_n5e95le(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_n5e95le_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_n5e95le_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u50pgu2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u50pgu2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u50pgu2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
extern const uint8_t gm_s0i3i86nphpsh[6];
extern const uint8_t gm_s0iqiubfm7e7e[7];
extern const uint8_t gm_s0k04b3r99uqd[10];
extern const uint8_t gm_s0lrfrtvffhu7[4];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0m9d22aen6f8[2];
extern const uint8_t gm_s15tjb1oda5hu[6];
extern const uint8_t gm_s1rqgg2ibsis6[10];
extern const uint8_t gm_s22g482qk7a40[3];
extern const uint8_t gm_s2737i1iq57nf[5];
extern const uint8_t gm_s2v5amvfkfoll[3];
extern const uint8_t gm_s3cv29r83pgn4[6];
extern const uint8_t gm_s3ndsddjcvskd[3];
extern const uint8_t gm_s3p8gug7bvl1p[3];
extern const uint8_t gm_s4imhc4v1tf2p[10];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s579fb7l5l6df[3];
extern const uint8_t gm_s5j8t1cg2erp9[8];
extern const uint8_t gm_s6groq37ram3h[6];
extern const uint8_t gm_s6gt8b7hsisgu[3];
extern const uint8_t gm_s7mhpbh399e5s[4];
extern const uint8_t gm_s929lennfd3g6[5];
extern const uint8_t gm_s9cb6j5ok7bdk[3];
extern const uint8_t gm_sb7t8ia5pj1l5[19];
extern const uint8_t gm_sbvutvpa8pe3d[3];
extern const uint8_t gm_sc1a16455dk1f[3];
extern const uint8_t gm_scp1b2sk2nlmr[8];
extern const uint8_t gm_sd66vi8qjocp9[5];
extern const uint8_t gm_sdbvaa960ee0f[5];
extern const uint8_t gm_sddmbtkcc2n83[11];
extern const uint8_t gm_segch6a5dme9u[5];
extern const uint8_t gm_sehko5bb96s6p[5];
extern const uint8_t gm_sfif278eeflhm[4];
extern const uint8_t gm_sfqmvjqk1sdmt[6];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_shsv7bl83q04d[9];
extern const uint8_t gm_si7vj1dcaqhfd[5];
extern const uint8_t gm_sic5vsema0r36[8];
extern const uint8_t gm_sitlbs33jqqal[2];
extern const uint8_t gm_sj21lfdl9q0t4[6];
extern const uint8_t gm_sjq55q61p743j[3];
extern const uint8_t gm_sl5h9isb3bijl[5];
extern const uint8_t gm_slolcr6ikvg33[7];
extern const uint8_t gm_sm337p11h7spc[8];
extern const uint8_t gm_smee1janbl2t9[3];
extern const uint8_t gm_snja7imrvdfb7[11];
extern const uint8_t gm_sns75reqq32d2[4];
extern const uint8_t gm_so31m6feg820p[4];
extern const uint8_t gm_sogehh8t1m7tn[6];
extern const uint8_t gm_soqt3jnmovq5l[4];
extern const uint8_t gm_sqm2dbl8kpvcq[4];
extern const uint8_t gm_squedv51820an[5];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcp2qdr7uqsmui[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srs1vrn2uaams[2];
extern const uint8_t gm_sut5kfu0n4de9[5];
extern const gm_tmpl gm_tpl9d1siq0c9pir;
extern const gm_tmpl gm_tplblsk2k5t46dn;
extern const gm_tmpl gm_tpld1ficc6ikf1e;
extern const gm_tmpl gm_tpldofkl5m8hqug;
extern const gm_tmpl gm_tplei8v65ors6jc;
extern const gm_tmpl gm_tplf3c2iulsht2e;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplngsd5kcuu6fv;
extern const gm_tmpl gm_tplolonhuuitsj2;
extern const gm_tmpl gm_tpls4d220l28nlk;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b) {
    return (a[0] != 0) == (b[0] != 0);
}
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint16_t, a) == GM_LD(uint16_t, b);
}
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq929lennfd3(a + 0, b + 0)) return false;
    if (!gm_eq9oqmmiu8qc(a + 2, b + 2)) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_adt_name_h7mjik7(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_adt_name_h7mjik7 F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 144));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 144) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 336, 59);
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t3) + (uintptr_t)t5 * 16));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_computed_text_cgahd4q(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_computed_text_cgahd4q F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 304));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 304) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 367, 64);
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t3) + (uintptr_t)t5 * 16));
    F.ret = t6;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_name_prpp0ip(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_effect_name_prpp0ip F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 224));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 224) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 351, 62);
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t3) + (uintptr_t)t5 * 16));
    F.ret = t6;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_0cs85gs F;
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
        gm_b0_1 t16 = gm_f_regrow_3cp9o8d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 1);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 1)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_0cs85gs F;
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
        gm_b0_1 t16 = gm_f_regrow_3cp9o8d_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 1);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 1)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_0cs85gs F;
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
        gm_b0_1 t16 = gm_f_regrow_3cp9o8d_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 1);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 1)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e5gmhe7(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0) {
    struct gm_fr_format_e5gmhe7 F;
    gm_tdqbns26udv5e gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdqbns26udv5e t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_4mujj14((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e5gmhe7_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0) {
    struct gm_fr_format_e5gmhe7 F;
    gm_tdqbns26udv5e gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdqbns26udv5e t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_4mujj14_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e5gmhe7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0) {
    struct gm_fr_format_e5gmhe7 F;
    gm_tdqbns26udv5e gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdqbns26udv5e t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_4mujj14_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gu67n99(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0) {
    struct gm_fr_format_gu67n99 F;
    gm_tidu2er0d7h95 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tidu2er0d7h95 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_6dvr333((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gu67n99_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0) {
    struct gm_fr_format_gu67n99 F;
    gm_tidu2er0d7h95 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tidu2er0d7h95 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_6dvr333_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gu67n99_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0) {
    struct gm_fr_format_gu67n99 F;
    gm_tidu2er0d7h95 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tidu2er0d7h95 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_6dvr333_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_unit_n83ttnb F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* elems */
    GM_STACK_CHECK_SHALLOW(&F, 127u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    {
        {
            void * t4 = gm_l0;
            gm_t88rcucg1b7uk t5 = gm_l1;
            gm_f_kind_jcnt4hm((void *)&gm_l4, t4, GM_CONV(gm_csguankko4lmhd, t5));
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)12ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t10 = ((t9 == ((uint64_t)0ULL)));
            gm_l3 = t10;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l3 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t11 = gm_l3;
    F.ret = t11;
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
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_name_rbnop5l(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_param_name_rbnop5l F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 264));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 264) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 358, 61);
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t3) + (uintptr_t)t5 * 16));
    F.ret = t6;
    goto gm_fret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_t83rg2m F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ijtp9lo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_t83rg2m F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ijtp9lo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_t83rg2m F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ijtp9lo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3cp9o8d F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3cp9o8d F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)1ULL), ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3cp9o8d F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_effects_vieja9u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_show_effects_vieja9u F;
    void * gm_l0; /* t */
    void * gm_l1; /* set */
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
    gm_b0_1 t8 = gm_f_effects_mg3vf2a((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_effects_vieja9u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_show_effects_vieja9u F;
    void * gm_l0; /* t */
    void * gm_l1; /* set */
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
    gm_b0_1 t8 = gm_f_effects_mg3vf2a_sso7d0d((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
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
        gm_f_list_uvfu1k1_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL);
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
    gm_b0_1 t8 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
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
        gm_f_list_uvfu1k1_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL);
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
    gm_b0_1 t8 = gm_f_effect_ref_6sjtehp_s8bq5vr((void *)NULL, cx, NULL, t6, t7);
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
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 184));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 184) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 344, 56);
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t3) + (uintptr_t)t5 * 4));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_0f0dp07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tu0pangbbaeec a1) {
    struct gm_fr_write_0f0dp07 F;
    void * gm_l0; /* l */
    gm_tu0pangbbaeec gm_l1; /* args */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tu0pangbbaeec t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_so31m6feg820p));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_kfkm5rj((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpldofkl5m8hqug), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_0f0dp07_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tu0pangbbaeec a1) {
    struct gm_fr_write_0f0dp07 F;
    void * gm_l0; /* l */
    gm_tu0pangbbaeec gm_l1; /* args */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tu0pangbbaeec t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_so31m6feg820p));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_kfkm5rj_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpldofkl5m8hqug), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_0f0dp07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tu0pangbbaeec a1) {
    struct gm_fr_write_0f0dp07 F;
    void * gm_l0; /* l */
    gm_tu0pangbbaeec gm_l1; /* args */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tu0pangbbaeec t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_so31m6feg820p));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_kfkm5rj_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpldofkl5m8hqug), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2q6gmep(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_2q6gmep F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s0k04b3r99uqd));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplblsk2k5t46dn), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2q6gmep_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_2q6gmep F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s0k04b3r99uqd));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplblsk2k5t46dn), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2q6gmep_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_2q6gmep F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s0k04b3r99uqd));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplblsk2k5t46dn), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_8gmb252(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_8gmb252 F;
    void * gm_l0; /* l */
    gm_tvaas22dl64e0 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b0_1 t4 = gm_f_write_2jdd77g((void *)NULL, cx, NULL, t2, &(*(gm_tvaas22dl64e0 *)((uint8_t *)a1)), ((void *)&gm_tplei8v65ors6jc), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_8gmb252_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_8gmb252 F;
    void * gm_l0; /* l */
    gm_tvaas22dl64e0 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b0_1 t4 = gm_f_write_2jdd77g_s8bq5vr((void *)NULL, cx, NULL, t2, &(*(gm_tvaas22dl64e0 *)((uint8_t *)a1)), ((void *)&gm_tplei8v65ors6jc), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_8gmb252_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_8gmb252 F;
    void * gm_l0; /* l */
    gm_tvaas22dl64e0 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b0_1 t4 = gm_f_write_2jdd77g_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tvaas22dl64e0 *)((uint8_t *)a1)), ((void *)&gm_tplei8v65ors6jc), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_e9824eu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_e9824eu F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sqm2dbl8kpvcq));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplf3c2iulsht2e), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_e9824eu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_e9824eu F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sqm2dbl8kpvcq));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_jog5i62_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplf3c2iulsht2e), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_e9824eu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_e9824eu F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sqm2dbl8kpvcq));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplf3c2iulsht2e), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g9nufph(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_g9nufph F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sd66vi8qjocp9));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplngsd5kcuu6fv), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g9nufph_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_g9nufph F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sd66vi8qjocp9));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_jog5i62_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplngsd5kcuu6fv), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_g9nufph_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_g9nufph F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sd66vi8qjocp9));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplngsd5kcuu6fv), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kki8q0t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_kki8q0t F;
    void * gm_l0; /* l */
    gm_t9qkh0rsooc8d gm_l1; /* args */
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_snja7imrvdfb7));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_uqn5uk3((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl9d1siq0c9pir), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kki8q0t_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_kki8q0t F;
    void * gm_l0; /* l */
    gm_t9qkh0rsooc8d gm_l1; /* args */
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_snja7imrvdfb7));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_uqn5uk3_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl9d1siq0c9pir), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kki8q0t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_kki8q0t F;
    void * gm_l0; /* l */
    gm_t9qkh0rsooc8d gm_l1; /* args */
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_snja7imrvdfb7));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_uqn5uk3_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl9d1siq0c9pir), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_m28h1lv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_m28h1lv F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sut5kfu0n4de9));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpld1ficc6ikf1e), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_m28h1lv_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_m28h1lv F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sut5kfu0n4de9));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_jog5i62_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpld1ficc6ikf1e), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_m28h1lv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_m28h1lv F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sut5kfu0n4de9));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpld1ficc6ikf1e), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_n5e95le(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_n5e95le F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sddmbtkcc2n83));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplolonhuuitsj2), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_n5e95le_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_n5e95le F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sddmbtkcc2n83));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplolonhuuitsj2), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_n5e95le_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_n5e95le F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sddmbtkcc2n83));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplolonhuuitsj2), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u50pgu2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_u50pgu2 F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_si7vj1dcaqhfd));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpls4d220l28nlk), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u50pgu2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_u50pgu2 F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_si7vj1dcaqhfd));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_s8bq5vr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpls4d220l28nlk), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_u50pgu2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_u50pgu2 F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_si7vj1dcaqhfd));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_hqo1u7h_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpls4d220l28nlk), t4);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_args_881ap90(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_args_881ap90 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* args */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    gm_t88rcucg1b7uk gm_l7; /* t */
    gm_t428ue2u3hf5g gm_l8; /* k */
    GM_STACK_CHECK(&F, 517u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdr8bh2bm3fc8 gm_l9;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l2 = t13;
    {
        for (;;) {
            uint64_t t14 = gm_l2;
            uint8_t t15 = (t14 > ((uint64_t)0ULL));
            if (!t15) {
                goto gm_lb1;
            }
            void * t16 = gm_l0;
            void * t17 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint64_t t19 = gm_l2;
            uint64_t x22 = t19;
            uint64_t r20 = (uint64_t)(x22 - ((uint64_t)1ULL)); bool o21 = r20 > x22;
            if (o21) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 204, 41);
            uint64_t t23 = r20;
            if ((uintptr_t)t23 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t23, t18, gm_srcp2qdr7uqsmui, 204, 36);
            uint8_t t24 = gm_f_is_empty_set_3vntabf(t16, &(*(gm_toa2vhe3l4hfr *)(((uint8_t *)t17) + (uintptr_t)t23 * 40)));
            if (!t24) {
                goto gm_lb1;
            }
            {
                uint64_t t25 = gm_l2;
                uint64_t x28 = t25;
                uint64_t r26 = (uint64_t)(x28 - ((uint64_t)1ULL)); bool o27 = r26 > x28;
                if (o27) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 204, 51);
                uint64_t t29 = r26;
                gm_l2 = t29;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t30 = gm_l2;
    uint8_t t31 = ((t30 == ((uint64_t)0ULL)));
    if (t31) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t32 = gm_l0;
    void * t33 = GM_LD(void *, (((uint8_t *)t32) + 8));
    gm_b0_1 t34 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t33, ((uint8_t)40ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t35 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t37 = gm_l2;
    uint64_t t38 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t39 = (uintptr_t)t37;
    if (t38 > t39 || t39 > (uintptr_t)t36) gm_trap_slice(t38, t39, t36, gm_srcp2qdr7uqsmui, 207, 27);
    uint64_t t40 = ((uintptr_t)t37) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t41;
    GM_ST(void *, (uint8_t *)&t41, (void *)(((uint8_t *)t35 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(t40));
    gm_l3 = t41;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t42 = gm_l4;
            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t44 = (t42 < t43);
            if (!t44) {
                goto gm_lb4;
            }
            {
                {
                    uint64_t t45 = gm_l4;
                    void * t46 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t48 = gm_l4;
                    gm_toa2vhe3l4hfr t49 = GM_LD(gm_toa2vhe3l4hfr, (((uint8_t *)t46) + (uintptr_t)t48 * 40));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l9 + 0), t45);
                    GM_ST(gm_toa2vhe3l4hfr, ((uint8_t *)&gm_l9 + 8), t49);
                }
                {
                    {
                        uint64_t t50 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                        gm_l5 = t50;
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l9) + 8), 40);
                        uint64_t t51 = gm_l5;
                        uint8_t t52 = (t51 > ((uint64_t)0ULL));
                        if (t52) {
                            void * t53 = gm_l0;
                            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 8));
                            gm_b16_8 t55;
                            GM_ST(void *, (uint8_t *)&t55, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(2));
                            gm_b0_1 t56 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t54, t55);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t58 = (uint8_t)(t57 == ((uint8_t)0ULL));
                                if (!t58) {
                                    goto gm_lb10;
                                }
                                gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 8));
                                gm_l7 = t59;
                                void * t60 = gm_l0;
                                gm_t88rcucg1b7uk t61 = gm_l7;
                                gm_b0_1 t62 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t64 = (uint8_t)(t63 == ((uint8_t)1ULL));
                                if (!t64) {
                                    goto gm_lb11;
                                }
                                memmove(((uint8_t *)&gm_l8), (((uint8_t *)&F.l6) + 8), 32);
                                void * t65 = gm_l0;
                                void * t66 = (void *)((uint8_t *)&gm_l8);
                                gm_b0_1 t67 = gm_f_key_fr74f0n((void *)NULL, cx, NULL, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 209, 9);
                        }
gm_lb9:;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 207, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t68 = gm_l4;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t69;
        }
    }
gm_lb4:;
    void * t70 = gm_l0;
    void * t71 = GM_LD(void *, (((uint8_t *)t70) + 8));
    gm_b0_1 t72 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t71, ((uint8_t)41ULL));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_args_881ap90_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_args_881ap90 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* args */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    gm_t88rcucg1b7uk gm_l7; /* t */
    gm_t428ue2u3hf5g gm_l8; /* k */
    GM_STACK_CHECK(&F, 517u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdr8bh2bm3fc8 gm_l9;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l2 = t13;
    {
        for (;;) {
            uint64_t t14 = gm_l2;
            uint8_t t15 = (t14 > ((uint64_t)0ULL));
            if (!t15) {
                goto gm_lb1;
            }
            void * t16 = gm_l0;
            void * t17 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint64_t t19 = gm_l2;
            uint64_t x22 = t19;
            uint64_t r20 = (uint64_t)(x22 - ((uint64_t)1ULL)); bool o21 = r20 > x22;
            if (o21) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 204, 41);
            uint64_t t23 = r20;
            if ((uintptr_t)t23 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t23, t18, gm_srcp2qdr7uqsmui, 204, 36);
            uint8_t t24 = gm_f_is_empty_set_3vntabf(t16, &(*(gm_toa2vhe3l4hfr *)(((uint8_t *)t17) + (uintptr_t)t23 * 40)));
            if (!t24) {
                goto gm_lb1;
            }
            {
                uint64_t t25 = gm_l2;
                uint64_t x28 = t25;
                uint64_t r26 = (uint64_t)(x28 - ((uint64_t)1ULL)); bool o27 = r26 > x28;
                if (o27) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 204, 51);
                uint64_t t29 = r26;
                gm_l2 = t29;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t30 = gm_l2;
    uint8_t t31 = ((t30 == ((uint64_t)0ULL)));
    if (t31) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t32 = gm_l0;
    void * t33 = GM_LD(void *, (((uint8_t *)t32) + 8));
    gm_b0_1 t34 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t33, ((uint8_t)40ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t35 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t37 = gm_l2;
    uint64_t t38 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t39 = (uintptr_t)t37;
    if (t38 > t39 || t39 > (uintptr_t)t36) gm_trap_slice(t38, t39, t36, gm_srcp2qdr7uqsmui, 207, 27);
    uint64_t t40 = ((uintptr_t)t37) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t41;
    GM_ST(void *, (uint8_t *)&t41, (void *)(((uint8_t *)t35 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(t40));
    gm_l3 = t41;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t42 = gm_l4;
            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t44 = (t42 < t43);
            if (!t44) {
                goto gm_lb4;
            }
            {
                {
                    uint64_t t45 = gm_l4;
                    void * t46 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t48 = gm_l4;
                    gm_toa2vhe3l4hfr t49 = GM_LD(gm_toa2vhe3l4hfr, (((uint8_t *)t46) + (uintptr_t)t48 * 40));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l9 + 0), t45);
                    GM_ST(gm_toa2vhe3l4hfr, ((uint8_t *)&gm_l9 + 8), t49);
                }
                {
                    {
                        uint64_t t50 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                        gm_l5 = t50;
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l9) + 8), 40);
                        uint64_t t51 = gm_l5;
                        uint8_t t52 = (t51 > ((uint64_t)0ULL));
                        if (t52) {
                            void * t53 = gm_l0;
                            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 8));
                            gm_b16_8 t55;
                            GM_ST(void *, (uint8_t *)&t55, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(2));
                            gm_b0_1 t56 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t54, t55);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t58 = (uint8_t)(t57 == ((uint8_t)0ULL));
                                if (!t58) {
                                    goto gm_lb10;
                                }
                                gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 8));
                                gm_l7 = t59;
                                void * t60 = gm_l0;
                                gm_t88rcucg1b7uk t61 = gm_l7;
                                gm_b0_1 t62 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t64 = (uint8_t)(t63 == ((uint8_t)1ULL));
                                if (!t64) {
                                    goto gm_lb11;
                                }
                                memmove(((uint8_t *)&gm_l8), (((uint8_t *)&F.l6) + 8), 32);
                                void * t65 = gm_l0;
                                void * t66 = (void *)((uint8_t *)&gm_l8);
                                gm_b0_1 t67 = gm_f_key_fr74f0n_s8bq5vr((void *)NULL, cx, NULL, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 209, 9);
                        }
gm_lb9:;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 207, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t68 = gm_l4;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t69;
        }
    }
gm_lb4:;
    void * t70 = gm_l0;
    void * t71 = GM_LD(void *, (((uint8_t *)t70) + 8));
    gm_b0_1 t72 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t71, ((uint8_t)41ULL));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_args_881ap90_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_args_881ap90 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* args */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    gm_t88rcucg1b7uk gm_l7; /* t */
    gm_t428ue2u3hf5g gm_l8; /* k */
    GM_STACK_CHECK(&F, 517u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdr8bh2bm3fc8 gm_l9;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l2 = t13;
    {
        for (;;) {
            uint64_t t14 = gm_l2;
            uint8_t t15 = (t14 > ((uint64_t)0ULL));
            if (!t15) {
                goto gm_lb1;
            }
            void * t16 = gm_l0;
            void * t17 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint64_t t19 = gm_l2;
            uint64_t x22 = t19;
            uint64_t r20 = (uint64_t)(x22 - ((uint64_t)1ULL)); bool o21 = r20 > x22;
            if (o21) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 204, 41);
            uint64_t t23 = r20;
            if ((uintptr_t)t23 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t23, t18, gm_srcp2qdr7uqsmui, 204, 36);
            uint8_t t24 = gm_f_is_empty_set_3vntabf(t16, &(*(gm_toa2vhe3l4hfr *)(((uint8_t *)t17) + (uintptr_t)t23 * 40)));
            if (!t24) {
                goto gm_lb1;
            }
            {
                uint64_t t25 = gm_l2;
                uint64_t x28 = t25;
                uint64_t r26 = (uint64_t)(x28 - ((uint64_t)1ULL)); bool o27 = r26 > x28;
                if (o27) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 204, 51);
                uint64_t t29 = r26;
                gm_l2 = t29;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t30 = gm_l2;
    uint8_t t31 = ((t30 == ((uint64_t)0ULL)));
    if (t31) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t32 = gm_l0;
    void * t33 = GM_LD(void *, (((uint8_t *)t32) + 8));
    gm_b0_1 t34 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t33, ((uint8_t)40ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t35 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t37 = gm_l2;
    uint64_t t38 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t39 = (uintptr_t)t37;
    if (t38 > t39 || t39 > (uintptr_t)t36) gm_trap_slice(t38, t39, t36, gm_srcp2qdr7uqsmui, 207, 27);
    uint64_t t40 = ((uintptr_t)t37) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t41;
    GM_ST(void *, (uint8_t *)&t41, (void *)(((uint8_t *)t35 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(t40));
    gm_l3 = t41;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t42 = gm_l4;
            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t44 = (t42 < t43);
            if (!t44) {
                goto gm_lb4;
            }
            {
                {
                    uint64_t t45 = gm_l4;
                    void * t46 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t48 = gm_l4;
                    gm_toa2vhe3l4hfr t49 = GM_LD(gm_toa2vhe3l4hfr, (((uint8_t *)t46) + (uintptr_t)t48 * 40));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l9 + 0), t45);
                    GM_ST(gm_toa2vhe3l4hfr, ((uint8_t *)&gm_l9 + 8), t49);
                }
                {
                    {
                        uint64_t t50 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                        gm_l5 = t50;
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l9) + 8), 40);
                        uint64_t t51 = gm_l5;
                        uint8_t t52 = (t51 > ((uint64_t)0ULL));
                        if (t52) {
                            void * t53 = gm_l0;
                            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 8));
                            gm_b16_8 t55;
                            GM_ST(void *, (uint8_t *)&t55, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(2));
                            gm_b0_1 t56 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t54, t55);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t58 = (uint8_t)(t57 == ((uint8_t)0ULL));
                                if (!t58) {
                                    goto gm_lb10;
                                }
                                gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 8));
                                gm_l7 = t59;
                                void * t60 = gm_l0;
                                gm_t88rcucg1b7uk t61 = gm_l7;
                                gm_b0_1 t62 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t64 = (uint8_t)(t63 == ((uint8_t)1ULL));
                                if (!t64) {
                                    goto gm_lb11;
                                }
                                memmove(((uint8_t *)&gm_l8), (((uint8_t *)&F.l6) + 8), 32);
                                void * t65 = gm_l0;
                                void * t66 = (void *)((uint8_t *)&gm_l8);
                                gm_b0_1 t67 = gm_f_key_fr74f0n_sso7d0d((void *)NULL, cx, NULL, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 209, 9);
                        }
gm_lb9:;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 207, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t68 = gm_l4;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t69;
        }
    }
gm_lb4:;
    void * t70 = gm_l0;
    void * t71 = GM_LD(void *, (((uint8_t *)t70) + 8));
    gm_b0_1 t72 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t71, ((uint8_t)41ULL));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_components_dvsj2j9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_components_dvsj2j9 F;
    void * gm_l0; /* p */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    void * gm_l2; /* out */
    uint8_t gm_l3; /* signed */
    uint16_t gm_l4; /* bits */
    uint16_t gm_l5; /* bits */
    uint8_t gm_l6; /* c */
    gm_t88rcucg1b7uk gm_l7; /* t */
    uint8_t gm_l8; /* c */
    gm_t88rcucg1b7uk gm_l9; /* t */
    uint8_t gm_l10; /* c */
    gm_t88rcucg1b7uk gm_l11; /* t */
    uint64_t gm_l12; /* len */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_tnnjeerolos0a gm_l14; /* kind */
    gm_t88rcucg1b7uk gm_l15; /* e */
    gm_b16_8 gm_l16; /* elems */
    gm_b16_8 gm_l17; /* names */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    gm_t88rcucg1b7uk gm_l21; /* t */
    gm_t88rcucg1b7uk gm_l22; /* t */
    gm_t88rcucg1b7uk gm_l23; /* err */
    gm_t88rcucg1b7uk gm_l24; /* ok */
    uint32_t gm_l27; /* id */
    gm_b16_8 gm_l28; /* args */
    gm_b16_8 gm_l29; /* name */
    gm_t88rcucg1b7uk gm_l30; /* t */
    gm_t88rcucg1b7uk gm_l31; /* t */
    uint32_t gm_l32; /* id */
    gm_t88rcucg1b7uk gm_l33; /* len */
    gm_t88rcucg1b7uk gm_l34; /* elem */
    gm_t9qkh0rsooc8d gm_l35; /* op */
    gm_t88rcucg1b7uk gm_l36; /* lhs */
    gm_t88rcucg1b7uk gm_l37; /* rhs */
    gm_tqsk8dt6ib3qq gm_l38; /* <temporary array> */
    gm_b16_8 gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* i */
    gm_t88rcucg1b7uk gm_l42; /* t */
    gm_t428ue2u3hf5g gm_l43; /* k */
    uint32_t gm_l44; /* id */
    gm_tnpifv20irnph gm_l45; /* set */
    GM_STACK_CHECK(&F, 2549u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tlehlk3mrhb8h gm_l46;
    gm_b16_8 gm_l47;
    gm_b16_8 gm_l48;
    gm_b16_8 gm_l49;
    gm_b16_8 gm_l50;
    gm_tlcm4lvu3g1a8 gm_l51;
    gm_tlcm4lvu3g1a8 gm_l52;
    uint8_t gm_l53;
    gm_tlehlk3mrhb8h gm_l54;
    {
        void * t57 = gm_l0;
        void * t58 = GM_LD(void *, (((uint8_t *)t57) + 8));
        gm_l2 = t58;
        void * t59 = gm_l0;
        void * t60 = GM_LD(void *, ((uint8_t *)t59));
        gm_t88rcucg1b7uk t61 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l46, t60, GM_CONV(gm_csguankko4lmhd, t61));
        {
            {
                {
                    uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t63 = (uint8_t)(t62 == ((uint8_t)0ULL));
                    if (!t63) {
                        goto gm_lb2;
                    }
                    uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l3 = t64;
                    uint16_t t65 = GM_LD(uint16_t, ((((uint8_t *)&gm_l46) + 8) + 2));
                    gm_l4 = t65;
                    void * t66 = gm_l2;
                    uint8_t t67 = gm_l3;
                    if (t67) {
                        gm_b16_8 t68;
                        GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sitlbs33jqqal));
                        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(1));
                        gm_l47 = t68;
                    } else {
                        gm_b16_8 t69;
                        GM_ST(void *, (uint8_t *)&t69, (void *)(gm_s0m9d22aen6f8));
                        GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(1));
                        gm_l47 = t69;
                    }
                    gm_b16_8 t70 = gm_l47;
                    uint16_t t71 = gm_l4;
                    gm_tvaas22dl64e0 t72;
                    GM_ST(uint16_t, (uint8_t *)&t72 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&t72 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t72 + 0), t70);
                    GM_ST(uint16_t, ((uint8_t *)&t72 + 16), t71);
                    gm_b0_1 t73 = gm_f_write_8gmb252((void *)NULL, cx, NULL, t66, &t72);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t75 = (uint8_t)(t74 == ((uint8_t)1ULL));
                    if (!t75) {
                        goto gm_lb3;
                    }
                    void * t76 = gm_l2;
                    gm_b16_8 t77;
                    GM_ST(void *, (uint8_t *)&t77, (void *)(gm_s6groq37ram3h));
                    GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(5));
                    gm_b0_1 t78 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t76, t77);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)2ULL));
                    if (!t80) {
                        goto gm_lb4;
                    }
                    void * t81 = gm_l2;
                    gm_b16_8 t82;
                    GM_ST(void *, (uint8_t *)&t82, (void *)(gm_s0i3i86nphpsh));
                    GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(5));
                    gm_b0_1 t83 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t81, t82);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb4:;
                {
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)3ULL));
                    if (!t85) {
                        goto gm_lb5;
                    }
                    uint16_t t86 = GM_LD(uint16_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l5 = t86;
                    void * t87 = gm_l2;
                    uint16_t t88 = gm_l5;
                    gm_tu0pangbbaeec t89;
                    GM_ST(uint16_t, ((uint8_t *)&t89 + 0), t88);
                    gm_b0_1 t90 = gm_f_write_0f0dp07((void *)NULL, cx, NULL, t87, t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)4ULL));
                    if (!t92) {
                        goto gm_lb6;
                    }
                    void * t93 = gm_l2;
                    gm_b16_8 t94;
                    GM_ST(void *, (uint8_t *)&t94, (void *)(gm_s929lennfd3g6));
                    GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(4));
                    gm_b0_1 t95 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t93, t94);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t97 = (uint8_t)(t96 == ((uint8_t)5ULL));
                    if (!t97) {
                        goto gm_lb7;
                    }
                    void * t98 = gm_l2;
                    gm_b16_8 t99;
                    GM_ST(void *, (uint8_t *)&t99, (void *)(gm_s3cv29r83pgn4));
                    GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(5));
                    gm_b0_1 t100 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t98, t99);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t102 = (uint8_t)(t101 == ((uint8_t)6ULL));
                    if (!t102) {
                        goto gm_lb8;
                    }
                    void * t103 = gm_l2;
                    gm_b16_8 t104;
                    GM_ST(void *, (uint8_t *)&t104, (void *)(gm_s2737i1iq57nf));
                    GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(4));
                    gm_b0_1 t105 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t103, t104);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t107 = (uint8_t)(t106 == ((uint8_t)7ULL));
                    if (!t107) {
                        goto gm_lb9;
                    }
                    void * t108 = gm_l2;
                    gm_b16_8 t109;
                    GM_ST(void *, (uint8_t *)&t109, (void *)(gm_slolcr6ikvg33));
                    GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(6));
                    gm_b0_1 t110 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t108, t109);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t112 = (uint8_t)(t111 == ((uint8_t)8ULL));
                    if (!t112) {
                        goto gm_lb10;
                    }
                    uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l6 = t113;
                    gm_t88rcucg1b7uk t114 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l7 = t114;
                    void * t115 = gm_l2;
                    uint8_t t116 = gm_l6;
                    if (t116) {
                        gm_b16_8 t117;
                        GM_ST(void *, (uint8_t *)&t117, (void *)(gm_sm337p11h7spc));
                        GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(7));
                        gm_l48 = t117;
                    } else {
                        gm_b16_8 t118;
                        GM_ST(void *, (uint8_t *)&t118, (void *)(gm_srs1vrn2uaams));
                        GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(1));
                        gm_l48 = t118;
                    }
                    gm_b16_8 t119 = gm_l48;
                    gm_b0_1 t120 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t115, t119);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t121 = gm_l0;
                    gm_t88rcucg1b7uk t122 = gm_l7;
                    gm_b0_1 t123 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t121, t122);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb10:;
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)9ULL));
                    if (!t125) {
                        goto gm_lb11;
                    }
                    uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l8 = t126;
                    gm_t88rcucg1b7uk t127 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l9 = t127;
                    void * t128 = gm_l2;
                    uint8_t t129 = gm_l8;
                    if (t129) {
                        gm_b16_8 t130;
                        GM_ST(void *, (uint8_t *)&t130, (void *)(gm_s1rqgg2ibsis6));
                        GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(9));
                        gm_l49 = t130;
                    } else {
                        gm_b16_8 t131;
                        GM_ST(void *, (uint8_t *)&t131, (void *)(gm_sfif278eeflhm));
                        GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(3));
                        gm_l49 = t131;
                    }
                    gm_b16_8 t132 = gm_l49;
                    gm_b0_1 t133 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t128, t132);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t134 = gm_l0;
                    gm_t88rcucg1b7uk t135 = gm_l9;
                    gm_b0_1 t136 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t134, t135);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t138 = (uint8_t)(t137 == ((uint8_t)10ULL));
                    if (!t138) {
                        goto gm_lb12;
                    }
                    uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l10 = t139;
                    gm_t88rcucg1b7uk t140 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l11 = t140;
                    {
                        {
                            uint8_t t141 = gm_l10;
                            if (!t141) {
                                goto gm_lb14;
                            }
                            {
                                void * t142 = gm_l0;
                                void * t143 = GM_LD(void *, ((uint8_t *)t142));
                                gm_t88rcucg1b7uk t144 = gm_l11;
                                gm_tlehlk3mrhb8h t145;
                                gm_f_kind_jcnt4hm((void *)&t145, t143, GM_CONV(gm_csguankko4lmhd, t144));
                                gm_tjcj4j2gbh6c8 t146;
                                GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)0));
                                GM_ST(uint16_t, ((uint8_t *)&t146 + 2), ((uint16_t)8ULL));
                                uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&t145) + 0));
                                uint8_t t148 = (uint8_t)(t147 == ((uint8_t)0ULL));
                                if (t148) {
                                    gm_tjcj4j2gbh6c8 t149 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t145) + 8));
                                    t148 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t149), ((uint8_t *)&t146));
                                }
                                uint8_t t150 = (uint8_t)(t148);
                                if (!t150) {
                                    goto gm_lb14;
                                }
                            }
                            void * t151 = gm_l2;
                            gm_b16_8 t152;
                            GM_ST(void *, (uint8_t *)&t152, (void *)(gm_s0iqiubfm7e7e));
                            GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(6));
                            gm_b0_1 t153 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t151, t152);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb13;
                        }
gm_lb14:;
                        void * t154 = gm_l2;
                        uint8_t t155 = gm_l10;
                        if (t155) {
                            gm_b16_8 t156;
                            GM_ST(void *, (uint8_t *)&t156, (void *)(gm_shsv7bl83q04d));
                            GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(8));
                            gm_l50 = t156;
                        } else {
                            gm_b16_8 t157;
                            GM_ST(void *, (uint8_t *)&t157, (void *)(gm_s3ndsddjcvskd));
                            GM_ST(uintptr_t, (uint8_t *)&t157 + 8, (uintptr_t)(2));
                            gm_l50 = t157;
                        }
                        gm_b16_8 t158 = gm_l50;
                        gm_b0_1 t159 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t154, t158);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t160 = gm_l0;
                        gm_t88rcucg1b7uk t161 = gm_l11;
                        gm_b0_1 t162 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t160, t161);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb13:;
                    goto gm_lb1;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t164 = (uint8_t)(t163 == ((uint8_t)11ULL));
                    if (!t164) {
                        goto gm_lb15;
                    }
                    uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l12 = t165;
                    gm_t88rcucg1b7uk t166 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 8));
                    gm_l13 = t166;
                    gm_tnnjeerolos0a t167 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l46) + 8) + 12));
                    gm_l14 = t167;
                    {
                        {
                            uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t169 = (uint8_t)(t168 == ((uint8_t)1ULL));
                            if (!t169) {
                                goto gm_lb17;
                            }
                            gm_t88rcucg1b7uk t170 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 4));
                            gm_l15 = t170;
                            void * t171 = gm_l2;
                            gm_b0_1 t172 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t171, ((uint8_t)91ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t173 = gm_l0;
                            gm_t88rcucg1b7uk t174 = gm_l15;
                            gm_b0_1 t175 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t173, t174);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t176 = gm_l2;
                            gm_b0_1 t177 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t176, ((uint8_t)93ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t179 = (uint8_t)(t178 == ((uint8_t)2ULL));
                            if (!t179) {
                                goto gm_lb18;
                            }
                            void * t180 = gm_l2;
                            uint64_t t181 = gm_l12;
                            gm_t4ce0jd3tdro4 t182;
                            GM_ST(uint64_t, ((uint8_t *)&t182 + 0), t181);
                            gm_b0_1 t183 = gm_f_write_n5e95le((void *)NULL, cx, NULL, t180, t182);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb18:;
                        {
                            uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t185 = (uint8_t)(t184 == ((uint8_t)3ULL));
                            if (!t185) {
                                goto gm_lb19;
                            }
                            void * t186 = gm_l2;
                            uint64_t t187 = gm_l12;
                            gm_t4ce0jd3tdro4 t188;
                            GM_ST(uint64_t, ((uint8_t *)&t188 + 0), t187);
                            gm_b0_1 t189 = gm_f_write_2q6gmep((void *)NULL, cx, NULL, t186, t188);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb19:;
                        {
                            uint8_t t190 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t191 = (uint8_t)(t190 == ((uint8_t)0ULL));
                            if (!t191) {
                                goto gm_lb20;
                            }
                            void * t192 = gm_l2;
                            uint64_t t193 = gm_l12;
                            gm_t4ce0jd3tdro4 t194;
                            GM_ST(uint64_t, ((uint8_t *)&t194 + 0), t193);
                            gm_b0_1 t195 = gm_f_write_u50pgu2((void *)NULL, cx, NULL, t192, t194);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 81, 13);
                    }
gm_lb16:;
                    void * t196 = gm_l0;
                    gm_t88rcucg1b7uk t197 = gm_l13;
                    gm_b0_1 t198 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t196, t197);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t200 = (uint8_t)(t199 == ((uint8_t)12ULL));
                    if (!t200) {
                        goto gm_lb21;
                    }
                    gm_b16_8 t201 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l46) + 8));
                    gm_l16 = t201;
                    gm_b16_8 t202 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l46) + 8) + 16));
                    gm_l17 = t202;
                    void * t203 = gm_l2;
                    gm_b0_1 t204 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t203, ((uint8_t)40ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t205 = gm_l16;
                    gm_l18 = t205;
                    gm_l19 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t206 = gm_l19;
                            uint64_t t207 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                            uint8_t t208 = (t206 < t207);
                            if (!t208) {
                                goto gm_lb22;
                            }
                            {
                                uint64_t t209 = gm_l19;
                                void * t210 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                uint64_t t211 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                uint64_t t212 = gm_l19;
                                gm_t88rcucg1b7uk t213 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t210) + (uintptr_t)t212 * 4));
                                gm_tlcm4lvu3g1a8 t214;
                                GM_ST(uint32_t, (uint8_t *)&t214 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t214 + 0), t209);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t214 + 8), t213);
                                gm_l51 = t214;
                                {
                                    {
                                        uint64_t t215 = GM_LD(uint64_t, ((uint8_t *)&gm_l51));
                                        gm_l20 = t215;
                                        gm_t88rcucg1b7uk t216 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l51) + 8));
                                        gm_l21 = t216;
                                        uint64_t t217 = gm_l20;
                                        uint8_t t218 = (t217 > ((uint64_t)0ULL));
                                        if (t218) {
                                            void * t219 = gm_l2;
                                            gm_b16_8 t220;
                                            GM_ST(void *, (uint8_t *)&t220, (void *)(gm_sg5gdnrith2i6));
                                            GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(2));
                                            gm_b0_1 t221 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t219, t220);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint64_t t222 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                        uint8_t t223 = (t222 > ((uint64_t)0ULL));
                                        if (t223) {
                                            void * t224 = gm_l2;
                                            void * t225 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                            uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                            uint64_t t227 = gm_l20;
                                            if ((uintptr_t)t227 >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)t227, t226, gm_srcp2qdr7uqsmui, 97, 54);
                                            gm_b16_8 t228 = GM_LD(gm_b16_8, (((uint8_t *)t225) + (uintptr_t)t227 * 16));
                                            gm_tnpifv20irnph t229;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t229 + 0), t228);
                                            gm_b0_1 t230 = gm_f_write_g9nufph((void *)NULL, cx, NULL, t224, t229);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t231 = gm_l0;
                                        gm_t88rcucg1b7uk t232 = gm_l21;
                                        gm_b0_1 t233 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t231, t232);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb25;
                                    }
gm_lb26:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 95, 13);
                                }
gm_lb25:;
                            }
gm_lb24:;
                            uint64_t t234 = gm_l19;
                            uint64_t t235 = (uint64_t)((uint64_t)t234 + (uint64_t)((uint64_t)1ULL));
                            gm_l19 = t235;
                        }
                    }
gm_lb22:;
                    {
                        {
                            uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t237 = ((t236 == ((uint64_t)1ULL)));
                            if (!t237) {
                                goto gm_lb28;
                            }
                            uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint8_t t239 = ((t238 == ((uint64_t)0ULL)));
                            if (!t239) {
                                goto gm_lb28;
                            }
                            void * t240 = gm_l2;
                            gm_b0_1 t241 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t240, ((uint8_t)44ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb27;
                        }
gm_lb28:;
                    }
gm_lb27:;
                    void * t242 = gm_l2;
                    gm_b0_1 t243 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t242, ((uint8_t)41ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t245 = (uint8_t)(t244 == ((uint8_t)13ULL));
                    if (!t245) {
                        goto gm_lb29;
                    }
                    gm_t88rcucg1b7uk t246 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                    gm_l22 = t246;
                    void * t247 = gm_l2;
                    gm_b0_1 t248 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t247, ((uint8_t)63ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t249 = gm_l0;
                    gm_t88rcucg1b7uk t250 = gm_l22;
                    gm_b0_1 t251 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t249, t250);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb29:;
                {
                    uint8_t t252 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t253 = (uint8_t)(t252 == ((uint8_t)14ULL));
                    if (!t253) {
                        goto gm_lb30;
                    }
                    gm_t88rcucg1b7uk t254 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                    gm_l23 = t254;
                    gm_t88rcucg1b7uk t255 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l24 = t255;
                    void * t256 = gm_l0;
                    gm_t88rcucg1b7uk t257 = gm_l23;
                    gm_b0_1 t258 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t256, t257);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t259 = gm_l2;
                    gm_b0_1 t260 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t259, ((uint8_t)33ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t261 = gm_l0;
                    gm_t88rcucg1b7uk t262 = gm_l24;
                    gm_b0_1 t263 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t261, t262);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb30:;
                {
                    uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t265 = (uint8_t)(t264 == ((uint8_t)15ULL));
                    if (!t265) {
                        goto gm_lb31;
                    }
                    memmove(((uint8_t *)&F.l25), (((uint8_t *)&gm_l46) + 8), 48);
                    void * t266 = gm_l0;
                    gm_b16_8 t267;
                    GM_ST(void *, (uint8_t *)&t267, (void *)(gm_s579fb7l5l6df));
                    GM_ST(uintptr_t, (uint8_t *)&t267 + 8, (uintptr_t)(2));
                    void * t268 = (void *)((uint8_t *)&F.l25);
                    gm_b0_1 t269 = gm_f_sig_uguln8a((void *)NULL, cx, NULL, t266, t267, t268);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb31:;
                {
                    uint8_t t270 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t271 = (uint8_t)(t270 == ((uint8_t)16ULL));
                    if (!t271) {
                        goto gm_lb32;
                    }
                    memmove(((uint8_t *)&F.l26), (((uint8_t *)&gm_l46) + 8), 48);
                    void * t272 = gm_l0;
                    gm_b16_8 t273;
                    GM_ST(void *, (uint8_t *)&t273, (void *)(gm_s7mhpbh399e5s));
                    GM_ST(uintptr_t, (uint8_t *)&t273 + 8, (uintptr_t)(3));
                    void * t274 = (void *)((uint8_t *)&F.l26);
                    gm_b0_1 t275 = gm_f_sig_uguln8a((void *)NULL, cx, NULL, t272, t273, t274);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb32:;
                {
                    uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t277 = (uint8_t)(t276 == ((uint8_t)17ULL));
                    if (!t277) {
                        goto gm_lb33;
                    }
                    uint32_t t278 = GM_LD(uint32_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l27 = t278;
                    gm_b16_8 t279 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l46) + 8) + 8));
                    gm_l28 = t279;
                    void * t280 = gm_l0;
                    void * t281 = GM_LD(void *, ((uint8_t *)t280));
                    uint32_t t282 = gm_l27;
                    gm_b16_8 t283 = gm_f_adt_name_h7mjik7(t281, t282);
                    gm_l29 = t283;
                    void * t284 = gm_l2;
                    gm_b16_8 t285 = gm_l29;
                    gm_b0_1 t286 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t284, t285);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                            uint8_t t288 = ((t287 == ((uint64_t)1ULL)));
                            if (!t288) {
                                goto gm_lb35;
                            }
                            gm_b16_8 t289 = gm_l29;
                            gm_b16_8 t290;
                            GM_ST(void *, (uint8_t *)&t290, (void *)(gm_sj21lfdl9q0t4));
                            GM_ST(uintptr_t, (uint8_t *)&t290 + 8, (uintptr_t)(5));
                            uint8_t t291 = gm_f_starts_with_6vvt01e(t289, t290);
                            if (!t291) {
                                goto gm_lb35;
                            }
                            {
                                {
                                    void * t292 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                    uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t293)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t293, gm_srcp2qdr7uqsmui, 120, 31);
                                    uint8_t t294 = GM_LD(uint8_t, ((((uint8_t *)t292) + (uintptr_t)((uint64_t)0ULL) * 40) + 0));
                                    uint8_t t295 = (uint8_t)(t294 == ((uint8_t)0ULL));
                                    if (!t295) {
                                        goto gm_lb37;
                                    }
                                    gm_t88rcucg1b7uk t296 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t292) + (uintptr_t)((uint64_t)0ULL) * 40) + 8));
                                    gm_l30 = t296;
                                    void * t297 = gm_l0;
                                    void * t298 = GM_LD(void *, ((uint8_t *)t297));
                                    uint32_t t299 = gm_l27;
                                    uint32_t t300 = gm_f_template_9o92cvv(t298, t299);
                                    uint32_t t301 = gm_l27;
                                    uint8_t t302 = ((t300 == t301));
                                    if (!t302) {
                                        goto gm_lb37;
                                    }
                                    void * t303 = gm_l0;
                                    gm_t88rcucg1b7uk t304 = gm_l30;
                                    gm_b0_1 t305 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t303, t304);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb36;
                                }
gm_lb37:;
                            }
gm_lb36:;
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
gm_lb35:;
                    }
gm_lb34:;
                    void * t306 = gm_l0;
                    gm_b16_8 t307 = gm_l28;
                    gm_b0_1 t308 = gm_f_args_881ap90((void *)NULL, cx, NULL, t306, t307);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb33:;
            }
            {
                {
                    uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t310 = (uint8_t)(t309 == ((uint8_t)18ULL));
                    if (!t310) {
                        goto gm_lb38;
                    }
                    gm_t88rcucg1b7uk t311 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                    gm_l31 = t311;
                    void * t312 = gm_l2;
                    gm_b16_8 t313;
                    GM_ST(void *, (uint8_t *)&t313, (void *)(gm_sfqmvjqk1sdmt));
                    GM_ST(uintptr_t, (uint8_t *)&t313 + 8, (uintptr_t)(5));
                    gm_b0_1 t314 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t312, t313);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t315 = gm_l0;
                    gm_t88rcucg1b7uk t316 = gm_l31;
                    gm_b0_1 t317 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t315, t316);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t318 = gm_l2;
                    gm_b0_1 t319 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t318, ((uint8_t)41ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb38:;
                {
                    uint8_t t320 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t321 = (uint8_t)(t320 == ((uint8_t)19ULL));
                    if (!t321) {
                        goto gm_lb39;
                    }
                    uint32_t t322 = GM_LD(uint32_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l32 = t322;
                    void * t323 = gm_l2;
                    void * t324 = gm_l0;
                    void * t325 = GM_LD(void *, ((uint8_t *)t324));
                    uint32_t t326 = gm_l32;
                    gm_b16_8 t327 = gm_f_param_name_rbnop5l(t325, t326);
                    gm_b0_1 t328 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t323, t327);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb39:;
                {
                    uint8_t t329 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t330 = (uint8_t)(t329 == ((uint8_t)20ULL));
                    if (!t330) {
                        goto gm_lb40;
                    }
                    gm_t88rcucg1b7uk t331 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                    gm_l33 = t331;
                    gm_t88rcucg1b7uk t332 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l34 = t332;
                    void * t333 = gm_l2;
                    gm_b0_1 t334 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t333, ((uint8_t)91ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t335 = gm_l0;
                    gm_t88rcucg1b7uk t336 = gm_l33;
                    gm_b0_1 t337 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t335, t336);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t338 = gm_l2;
                    gm_b0_1 t339 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t338, ((uint8_t)93ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t340 = gm_l0;
                    gm_t88rcucg1b7uk t341 = gm_l34;
                    gm_b0_1 t342 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t340, t341);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb40:;
                {
                    uint8_t t343 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t344 = (uint8_t)(t343 == ((uint8_t)22ULL));
                    if (!t344) {
                        goto gm_lb41;
                    }
                    gm_t9qkh0rsooc8d t345 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l46) + 8));
                    gm_l35 = t345;
                    gm_t88rcucg1b7uk t346 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l36 = t346;
                    gm_t88rcucg1b7uk t347 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 8));
                    gm_l37 = t347;
                    gm_t88rcucg1b7uk t348 = gm_l36;
                    gm_t88rcucg1b7uk t349 = gm_l37;
                    gm_tqsk8dt6ib3qq t350;
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t350 + 0), t348);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t350 + 4), t349);
                    gm_l38 = t350;
                    void * t351 = (void *)((uint8_t *)&gm_l38);
                    uint64_t t352 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t353;
                    GM_ST(void *, (uint8_t *)&t353, (void *)(((uint8_t *)t351 + (uintptr_t)((uint64_t)0ULL) * 4)));
                    GM_ST(uintptr_t, (uint8_t *)&t353 + 8, (uintptr_t)(t352));
                    gm_l39 = t353;
                    gm_l40 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t354 = gm_l40;
                            uint64_t t355 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                            uint8_t t356 = (t354 < t355);
                            if (!t356) {
                                goto gm_lb42;
                            }
                            {
                                uint64_t t357 = gm_l40;
                                void * t358 = GM_LD(void *, ((uint8_t *)&gm_l39));
                                uint64_t t359 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                uint64_t t360 = gm_l40;
                                gm_t88rcucg1b7uk t361 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t358) + (uintptr_t)t360 * 4));
                                gm_tlcm4lvu3g1a8 t362;
                                GM_ST(uint32_t, (uint8_t *)&t362 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t362 + 0), t357);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t362 + 8), t361);
                                gm_l52 = t362;
                                {
                                    {
                                        uint64_t t363 = GM_LD(uint64_t, ((uint8_t *)&gm_l52));
                                        gm_l41 = t363;
                                        gm_t88rcucg1b7uk t364 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l52) + 8));
                                        gm_l42 = t364;
                                        uint64_t t365 = gm_l41;
                                        uint8_t t366 = ((t365 == ((uint64_t)1ULL)));
                                        if (t366) {
                                            void * t367 = gm_l2;
                                            gm_t9qkh0rsooc8d t368 = gm_l35;
                                            gm_b16_8 t369 = gm_f_len_op_symbol_2qoiciu(t368);
                                            gm_tnpifv20irnph t370;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t370 + 0), t369);
                                            gm_b0_1 t371 = gm_f_write_m28h1lv((void *)NULL, cx, NULL, t367, t370);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t372 = gm_l0;
                                        void * t373 = GM_LD(void *, ((uint8_t *)t372));
                                        gm_t88rcucg1b7uk t374 = gm_l42;
                                        gm_f_kind_jcnt4hm((void *)&gm_l54, t373, GM_CONV(gm_csguankko4lmhd, t374));
                                        {
                                            {
                                                uint8_t t375 = GM_LD(uint8_t, (((uint8_t *)&gm_l54) + 0));
                                                uint8_t t376 = (uint8_t)(t375 == ((uint8_t)22ULL));
                                                if (!t376) {
                                                    goto gm_lb48;
                                                }
                                                gm_l53 = ((uint8_t)1);
                                                goto gm_lb47;
                                            }
gm_lb48:;
                                            {
                                                gm_l53 = ((uint8_t)0);
                                                goto gm_lb47;
                                            }
gm_lb49:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 140, 20);
                                        }
gm_lb47:;
                                        uint8_t t377 = gm_l53;
                                        if (t377) {
                                            void * t378 = gm_l2;
                                            gm_b0_1 t379 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t378, ((uint8_t)40ULL));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t380 = gm_l0;
                                            gm_t88rcucg1b7uk t381 = gm_l42;
                                            gm_b0_1 t382 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t380, t381);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t383 = gm_l2;
                                            gm_b0_1 t384 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t383, ((uint8_t)41ULL));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        } else {
                                            void * t385 = gm_l0;
                                            gm_t88rcucg1b7uk t386 = gm_l42;
                                            gm_b0_1 t387 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t385, t386);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb45;
                                    }
gm_lb46:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 138, 13);
                                }
gm_lb45:;
                            }
gm_lb44:;
                            uint64_t t388 = gm_l40;
                            uint64_t t389 = (uint64_t)((uint64_t)t388 + (uint64_t)((uint64_t)1ULL));
                            gm_l40 = t389;
                        }
                    }
gm_lb42:;
                    goto gm_lb1;
                }
gm_lb41:;
            }
            {
                {
                    uint8_t t390 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t391 = (uint8_t)(t390 == ((uint8_t)21ULL));
                    if (!t391) {
                        goto gm_lb50;
                    }
                    memmove(((uint8_t *)&gm_l43), (((uint8_t *)&gm_l46) + 8), 32);
                    void * t392 = gm_l0;
                    void * t393 = (void *)((uint8_t *)&gm_l43);
                    gm_b0_1 t394 = gm_f_key_fr74f0n((void *)NULL, cx, NULL, t392, t393);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb50:;
                {
                    uint8_t t395 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t396 = (uint8_t)(t395 == ((uint8_t)23ULL));
                    if (!t396) {
                        goto gm_lb51;
                    }
                    uint32_t t397 = GM_LD(uint32_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l44 = t397;
                    void * t398 = gm_l2;
                    void * t399 = gm_l0;
                    void * t400 = GM_LD(void *, ((uint8_t *)t399));
                    uint32_t t401 = gm_l44;
                    gm_b16_8 t402 = gm_f_computed_text_cgahd4q(t400, t401);
                    gm_b0_1 t403 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t398, t402);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb51:;
                {
                    uint8_t t404 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t405 = (uint8_t)(t404 == ((uint8_t)25ULL));
                    if (!t405) {
                        goto gm_lb52;
                    }
                    gm_tnpifv20irnph t406 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l46) + 8));
                    gm_l45 = t406;
                    void * t407 = gm_l0;
                    void * t408 = (void *)((uint8_t *)&gm_l45);
                    gm_b0_1 t409 = gm_f_effects_mg3vf2a((void *)NULL, cx, NULL, t407, t408);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb52:;
                {
                    uint8_t t410 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t411 = (uint8_t)(t410 == ((uint8_t)26ULL));
                    if (!t411) {
                        goto gm_lb53;
                    }
                    void * t412 = gm_l2;
                    gm_b16_8 t413;
                    GM_ST(void *, (uint8_t *)&t413, (void *)(gm_sic5vsema0r36));
                    GM_ST(uintptr_t, (uint8_t *)&t413 + 8, (uintptr_t)(7));
                    gm_b0_1 t414 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t412, t413);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb53:;
                {
                    uint8_t t415 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t416 = (uint8_t)(t415 == ((uint8_t)24ULL));
                    if (!t416) {
                        goto gm_lb54;
                    }
                    void * t417 = gm_l2;
                    gm_b16_8 t418;
                    GM_ST(void *, (uint8_t *)&t418, (void *)(gm_s4imhc4v1tf2p));
                    GM_ST(uintptr_t, (uint8_t *)&t418 + 8, (uintptr_t)(9));
                    gm_b0_1 t419 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t417, t418);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb54:;
                {
                    uint8_t t420 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t421 = (uint8_t)(t420 == ((uint8_t)27ULL));
                    if (!t421) {
                        goto gm_lb55;
                    }
                    void * t422 = gm_l2;
                    gm_b16_8 t423;
                    GM_ST(void *, (uint8_t *)&t423, (void *)(gm_scp1b2sk2nlmr));
                    GM_ST(uintptr_t, (uint8_t *)&t423 + 8, (uintptr_t)(7));
                    gm_b0_1 t424 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t422, t423);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb55:;
                gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 55, 5);
            }
        }
gm_lb1:;
    }
    {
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
__attribute__((aligned(4))) gm_b0_1 gm_f_components_dvsj2j9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_components_dvsj2j9 F;
    void * gm_l0; /* p */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    void * gm_l2; /* out */
    uint8_t gm_l3; /* signed */
    uint16_t gm_l4; /* bits */
    uint16_t gm_l5; /* bits */
    uint8_t gm_l6; /* c */
    gm_t88rcucg1b7uk gm_l7; /* t */
    uint8_t gm_l8; /* c */
    gm_t88rcucg1b7uk gm_l9; /* t */
    uint8_t gm_l10; /* c */
    gm_t88rcucg1b7uk gm_l11; /* t */
    uint64_t gm_l12; /* len */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_tnnjeerolos0a gm_l14; /* kind */
    gm_t88rcucg1b7uk gm_l15; /* e */
    gm_b16_8 gm_l16; /* elems */
    gm_b16_8 gm_l17; /* names */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    gm_t88rcucg1b7uk gm_l21; /* t */
    gm_t88rcucg1b7uk gm_l22; /* t */
    gm_t88rcucg1b7uk gm_l23; /* err */
    gm_t88rcucg1b7uk gm_l24; /* ok */
    uint32_t gm_l27; /* id */
    gm_b16_8 gm_l28; /* args */
    gm_b16_8 gm_l29; /* name */
    gm_t88rcucg1b7uk gm_l30; /* t */
    gm_t88rcucg1b7uk gm_l31; /* t */
    uint32_t gm_l32; /* id */
    gm_t88rcucg1b7uk gm_l33; /* len */
    gm_t88rcucg1b7uk gm_l34; /* elem */
    gm_t9qkh0rsooc8d gm_l35; /* op */
    gm_t88rcucg1b7uk gm_l36; /* lhs */
    gm_t88rcucg1b7uk gm_l37; /* rhs */
    gm_tqsk8dt6ib3qq gm_l38; /* <temporary array> */
    gm_b16_8 gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* i */
    gm_t88rcucg1b7uk gm_l42; /* t */
    gm_t428ue2u3hf5g gm_l43; /* k */
    uint32_t gm_l44; /* id */
    gm_tnpifv20irnph gm_l45; /* set */
    GM_STACK_CHECK(&F, 2549u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tlehlk3mrhb8h gm_l46;
    gm_b16_8 gm_l47;
    gm_b16_8 gm_l48;
    gm_b16_8 gm_l49;
    gm_b16_8 gm_l50;
    gm_tlcm4lvu3g1a8 gm_l51;
    gm_tlcm4lvu3g1a8 gm_l52;
    uint8_t gm_l53;
    gm_tlehlk3mrhb8h gm_l54;
    {
        void * t57 = gm_l0;
        void * t58 = GM_LD(void *, (((uint8_t *)t57) + 8));
        gm_l2 = t58;
        void * t59 = gm_l0;
        void * t60 = GM_LD(void *, ((uint8_t *)t59));
        gm_t88rcucg1b7uk t61 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l46, t60, GM_CONV(gm_csguankko4lmhd, t61));
        {
            {
                {
                    uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t63 = (uint8_t)(t62 == ((uint8_t)0ULL));
                    if (!t63) {
                        goto gm_lb2;
                    }
                    uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l3 = t64;
                    uint16_t t65 = GM_LD(uint16_t, ((((uint8_t *)&gm_l46) + 8) + 2));
                    gm_l4 = t65;
                    void * t66 = gm_l2;
                    uint8_t t67 = gm_l3;
                    if (t67) {
                        gm_b16_8 t68;
                        GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sitlbs33jqqal));
                        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(1));
                        gm_l47 = t68;
                    } else {
                        gm_b16_8 t69;
                        GM_ST(void *, (uint8_t *)&t69, (void *)(gm_s0m9d22aen6f8));
                        GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(1));
                        gm_l47 = t69;
                    }
                    gm_b16_8 t70 = gm_l47;
                    uint16_t t71 = gm_l4;
                    gm_tvaas22dl64e0 t72;
                    GM_ST(uint16_t, (uint8_t *)&t72 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&t72 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t72 + 0), t70);
                    GM_ST(uint16_t, ((uint8_t *)&t72 + 16), t71);
                    gm_b0_1 t73 = gm_f_write_8gmb252_s8bq5vr((void *)NULL, cx, NULL, t66, &t72);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t75 = (uint8_t)(t74 == ((uint8_t)1ULL));
                    if (!t75) {
                        goto gm_lb3;
                    }
                    void * t76 = gm_l2;
                    gm_b16_8 t77;
                    GM_ST(void *, (uint8_t *)&t77, (void *)(gm_s6groq37ram3h));
                    GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(5));
                    gm_b0_1 t78 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t76, t77);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)2ULL));
                    if (!t80) {
                        goto gm_lb4;
                    }
                    void * t81 = gm_l2;
                    gm_b16_8 t82;
                    GM_ST(void *, (uint8_t *)&t82, (void *)(gm_s0i3i86nphpsh));
                    GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(5));
                    gm_b0_1 t83 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t81, t82);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb4:;
                {
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)3ULL));
                    if (!t85) {
                        goto gm_lb5;
                    }
                    uint16_t t86 = GM_LD(uint16_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l5 = t86;
                    void * t87 = gm_l2;
                    uint16_t t88 = gm_l5;
                    gm_tu0pangbbaeec t89;
                    GM_ST(uint16_t, ((uint8_t *)&t89 + 0), t88);
                    gm_b0_1 t90 = gm_f_write_0f0dp07_s8bq5vr((void *)NULL, cx, NULL, t87, t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)4ULL));
                    if (!t92) {
                        goto gm_lb6;
                    }
                    void * t93 = gm_l2;
                    gm_b16_8 t94;
                    GM_ST(void *, (uint8_t *)&t94, (void *)(gm_s929lennfd3g6));
                    GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(4));
                    gm_b0_1 t95 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t93, t94);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t97 = (uint8_t)(t96 == ((uint8_t)5ULL));
                    if (!t97) {
                        goto gm_lb7;
                    }
                    void * t98 = gm_l2;
                    gm_b16_8 t99;
                    GM_ST(void *, (uint8_t *)&t99, (void *)(gm_s3cv29r83pgn4));
                    GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(5));
                    gm_b0_1 t100 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t98, t99);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t102 = (uint8_t)(t101 == ((uint8_t)6ULL));
                    if (!t102) {
                        goto gm_lb8;
                    }
                    void * t103 = gm_l2;
                    gm_b16_8 t104;
                    GM_ST(void *, (uint8_t *)&t104, (void *)(gm_s2737i1iq57nf));
                    GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(4));
                    gm_b0_1 t105 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t103, t104);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t107 = (uint8_t)(t106 == ((uint8_t)7ULL));
                    if (!t107) {
                        goto gm_lb9;
                    }
                    void * t108 = gm_l2;
                    gm_b16_8 t109;
                    GM_ST(void *, (uint8_t *)&t109, (void *)(gm_slolcr6ikvg33));
                    GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(6));
                    gm_b0_1 t110 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t108, t109);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t112 = (uint8_t)(t111 == ((uint8_t)8ULL));
                    if (!t112) {
                        goto gm_lb10;
                    }
                    uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l6 = t113;
                    gm_t88rcucg1b7uk t114 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l7 = t114;
                    void * t115 = gm_l2;
                    uint8_t t116 = gm_l6;
                    if (t116) {
                        gm_b16_8 t117;
                        GM_ST(void *, (uint8_t *)&t117, (void *)(gm_sm337p11h7spc));
                        GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(7));
                        gm_l48 = t117;
                    } else {
                        gm_b16_8 t118;
                        GM_ST(void *, (uint8_t *)&t118, (void *)(gm_srs1vrn2uaams));
                        GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(1));
                        gm_l48 = t118;
                    }
                    gm_b16_8 t119 = gm_l48;
                    gm_b0_1 t120 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t115, t119);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t121 = gm_l0;
                    gm_t88rcucg1b7uk t122 = gm_l7;
                    gm_b0_1 t123 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t121, t122);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb10:;
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)9ULL));
                    if (!t125) {
                        goto gm_lb11;
                    }
                    uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l8 = t126;
                    gm_t88rcucg1b7uk t127 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l9 = t127;
                    void * t128 = gm_l2;
                    uint8_t t129 = gm_l8;
                    if (t129) {
                        gm_b16_8 t130;
                        GM_ST(void *, (uint8_t *)&t130, (void *)(gm_s1rqgg2ibsis6));
                        GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(9));
                        gm_l49 = t130;
                    } else {
                        gm_b16_8 t131;
                        GM_ST(void *, (uint8_t *)&t131, (void *)(gm_sfif278eeflhm));
                        GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(3));
                        gm_l49 = t131;
                    }
                    gm_b16_8 t132 = gm_l49;
                    gm_b0_1 t133 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t128, t132);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t134 = gm_l0;
                    gm_t88rcucg1b7uk t135 = gm_l9;
                    gm_b0_1 t136 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t134, t135);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t138 = (uint8_t)(t137 == ((uint8_t)10ULL));
                    if (!t138) {
                        goto gm_lb12;
                    }
                    uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l10 = t139;
                    gm_t88rcucg1b7uk t140 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l11 = t140;
                    {
                        {
                            uint8_t t141 = gm_l10;
                            if (!t141) {
                                goto gm_lb14;
                            }
                            {
                                void * t142 = gm_l0;
                                void * t143 = GM_LD(void *, ((uint8_t *)t142));
                                gm_t88rcucg1b7uk t144 = gm_l11;
                                gm_tlehlk3mrhb8h t145;
                                gm_f_kind_jcnt4hm((void *)&t145, t143, GM_CONV(gm_csguankko4lmhd, t144));
                                gm_tjcj4j2gbh6c8 t146;
                                GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)0));
                                GM_ST(uint16_t, ((uint8_t *)&t146 + 2), ((uint16_t)8ULL));
                                uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&t145) + 0));
                                uint8_t t148 = (uint8_t)(t147 == ((uint8_t)0ULL));
                                if (t148) {
                                    gm_tjcj4j2gbh6c8 t149 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t145) + 8));
                                    t148 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t149), ((uint8_t *)&t146));
                                }
                                uint8_t t150 = (uint8_t)(t148);
                                if (!t150) {
                                    goto gm_lb14;
                                }
                            }
                            void * t151 = gm_l2;
                            gm_b16_8 t152;
                            GM_ST(void *, (uint8_t *)&t152, (void *)(gm_s0iqiubfm7e7e));
                            GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(6));
                            gm_b0_1 t153 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t151, t152);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb13;
                        }
gm_lb14:;
                        void * t154 = gm_l2;
                        uint8_t t155 = gm_l10;
                        if (t155) {
                            gm_b16_8 t156;
                            GM_ST(void *, (uint8_t *)&t156, (void *)(gm_shsv7bl83q04d));
                            GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(8));
                            gm_l50 = t156;
                        } else {
                            gm_b16_8 t157;
                            GM_ST(void *, (uint8_t *)&t157, (void *)(gm_s3ndsddjcvskd));
                            GM_ST(uintptr_t, (uint8_t *)&t157 + 8, (uintptr_t)(2));
                            gm_l50 = t157;
                        }
                        gm_b16_8 t158 = gm_l50;
                        gm_b0_1 t159 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t154, t158);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t160 = gm_l0;
                        gm_t88rcucg1b7uk t161 = gm_l11;
                        gm_b0_1 t162 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t160, t161);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb13:;
                    goto gm_lb1;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t164 = (uint8_t)(t163 == ((uint8_t)11ULL));
                    if (!t164) {
                        goto gm_lb15;
                    }
                    uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l12 = t165;
                    gm_t88rcucg1b7uk t166 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 8));
                    gm_l13 = t166;
                    gm_tnnjeerolos0a t167 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l46) + 8) + 12));
                    gm_l14 = t167;
                    {
                        {
                            uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t169 = (uint8_t)(t168 == ((uint8_t)1ULL));
                            if (!t169) {
                                goto gm_lb17;
                            }
                            gm_t88rcucg1b7uk t170 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 4));
                            gm_l15 = t170;
                            void * t171 = gm_l2;
                            gm_b0_1 t172 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t171, ((uint8_t)91ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t173 = gm_l0;
                            gm_t88rcucg1b7uk t174 = gm_l15;
                            gm_b0_1 t175 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t173, t174);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t176 = gm_l2;
                            gm_b0_1 t177 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t176, ((uint8_t)93ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t179 = (uint8_t)(t178 == ((uint8_t)2ULL));
                            if (!t179) {
                                goto gm_lb18;
                            }
                            void * t180 = gm_l2;
                            uint64_t t181 = gm_l12;
                            gm_t4ce0jd3tdro4 t182;
                            GM_ST(uint64_t, ((uint8_t *)&t182 + 0), t181);
                            gm_b0_1 t183 = gm_f_write_n5e95le_s8bq5vr((void *)NULL, cx, NULL, t180, t182);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb18:;
                        {
                            uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t185 = (uint8_t)(t184 == ((uint8_t)3ULL));
                            if (!t185) {
                                goto gm_lb19;
                            }
                            void * t186 = gm_l2;
                            uint64_t t187 = gm_l12;
                            gm_t4ce0jd3tdro4 t188;
                            GM_ST(uint64_t, ((uint8_t *)&t188 + 0), t187);
                            gm_b0_1 t189 = gm_f_write_2q6gmep_s8bq5vr((void *)NULL, cx, NULL, t186, t188);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb19:;
                        {
                            uint8_t t190 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t191 = (uint8_t)(t190 == ((uint8_t)0ULL));
                            if (!t191) {
                                goto gm_lb20;
                            }
                            void * t192 = gm_l2;
                            uint64_t t193 = gm_l12;
                            gm_t4ce0jd3tdro4 t194;
                            GM_ST(uint64_t, ((uint8_t *)&t194 + 0), t193);
                            gm_b0_1 t195 = gm_f_write_u50pgu2_s8bq5vr((void *)NULL, cx, NULL, t192, t194);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 81, 13);
                    }
gm_lb16:;
                    void * t196 = gm_l0;
                    gm_t88rcucg1b7uk t197 = gm_l13;
                    gm_b0_1 t198 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t196, t197);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t200 = (uint8_t)(t199 == ((uint8_t)12ULL));
                    if (!t200) {
                        goto gm_lb21;
                    }
                    gm_b16_8 t201 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l46) + 8));
                    gm_l16 = t201;
                    gm_b16_8 t202 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l46) + 8) + 16));
                    gm_l17 = t202;
                    void * t203 = gm_l2;
                    gm_b0_1 t204 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t203, ((uint8_t)40ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t205 = gm_l16;
                    gm_l18 = t205;
                    gm_l19 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t206 = gm_l19;
                            uint64_t t207 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                            uint8_t t208 = (t206 < t207);
                            if (!t208) {
                                goto gm_lb22;
                            }
                            {
                                uint64_t t209 = gm_l19;
                                void * t210 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                uint64_t t211 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                uint64_t t212 = gm_l19;
                                gm_t88rcucg1b7uk t213 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t210) + (uintptr_t)t212 * 4));
                                gm_tlcm4lvu3g1a8 t214;
                                GM_ST(uint32_t, (uint8_t *)&t214 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t214 + 0), t209);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t214 + 8), t213);
                                gm_l51 = t214;
                                {
                                    {
                                        uint64_t t215 = GM_LD(uint64_t, ((uint8_t *)&gm_l51));
                                        gm_l20 = t215;
                                        gm_t88rcucg1b7uk t216 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l51) + 8));
                                        gm_l21 = t216;
                                        uint64_t t217 = gm_l20;
                                        uint8_t t218 = (t217 > ((uint64_t)0ULL));
                                        if (t218) {
                                            void * t219 = gm_l2;
                                            gm_b16_8 t220;
                                            GM_ST(void *, (uint8_t *)&t220, (void *)(gm_sg5gdnrith2i6));
                                            GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(2));
                                            gm_b0_1 t221 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t219, t220);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint64_t t222 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                        uint8_t t223 = (t222 > ((uint64_t)0ULL));
                                        if (t223) {
                                            void * t224 = gm_l2;
                                            void * t225 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                            uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                            uint64_t t227 = gm_l20;
                                            if ((uintptr_t)t227 >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)t227, t226, gm_srcp2qdr7uqsmui, 97, 54);
                                            gm_b16_8 t228 = GM_LD(gm_b16_8, (((uint8_t *)t225) + (uintptr_t)t227 * 16));
                                            gm_tnpifv20irnph t229;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t229 + 0), t228);
                                            gm_b0_1 t230 = gm_f_write_g9nufph_s8bq5vr((void *)NULL, cx, NULL, t224, t229);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t231 = gm_l0;
                                        gm_t88rcucg1b7uk t232 = gm_l21;
                                        gm_b0_1 t233 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t231, t232);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb25;
                                    }
gm_lb26:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 95, 13);
                                }
gm_lb25:;
                            }
gm_lb24:;
                            uint64_t t234 = gm_l19;
                            uint64_t t235 = (uint64_t)((uint64_t)t234 + (uint64_t)((uint64_t)1ULL));
                            gm_l19 = t235;
                        }
                    }
gm_lb22:;
                    {
                        {
                            uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t237 = ((t236 == ((uint64_t)1ULL)));
                            if (!t237) {
                                goto gm_lb28;
                            }
                            uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint8_t t239 = ((t238 == ((uint64_t)0ULL)));
                            if (!t239) {
                                goto gm_lb28;
                            }
                            void * t240 = gm_l2;
                            gm_b0_1 t241 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t240, ((uint8_t)44ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb27;
                        }
gm_lb28:;
                    }
gm_lb27:;
                    void * t242 = gm_l2;
                    gm_b0_1 t243 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t242, ((uint8_t)41ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t245 = (uint8_t)(t244 == ((uint8_t)13ULL));
                    if (!t245) {
                        goto gm_lb29;
                    }
                    gm_t88rcucg1b7uk t246 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                    gm_l22 = t246;
                    void * t247 = gm_l2;
                    gm_b0_1 t248 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t247, ((uint8_t)63ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t249 = gm_l0;
                    gm_t88rcucg1b7uk t250 = gm_l22;
                    gm_b0_1 t251 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t249, t250);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb29:;
                {
                    uint8_t t252 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t253 = (uint8_t)(t252 == ((uint8_t)14ULL));
                    if (!t253) {
                        goto gm_lb30;
                    }
                    gm_t88rcucg1b7uk t254 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                    gm_l23 = t254;
                    gm_t88rcucg1b7uk t255 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l24 = t255;
                    void * t256 = gm_l0;
                    gm_t88rcucg1b7uk t257 = gm_l23;
                    gm_b0_1 t258 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t256, t257);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t259 = gm_l2;
                    gm_b0_1 t260 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t259, ((uint8_t)33ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t261 = gm_l0;
                    gm_t88rcucg1b7uk t262 = gm_l24;
                    gm_b0_1 t263 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t261, t262);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb30:;
                {
                    uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t265 = (uint8_t)(t264 == ((uint8_t)15ULL));
                    if (!t265) {
                        goto gm_lb31;
                    }
                    memmove(((uint8_t *)&F.l25), (((uint8_t *)&gm_l46) + 8), 48);
                    void * t266 = gm_l0;
                    gm_b16_8 t267;
                    GM_ST(void *, (uint8_t *)&t267, (void *)(gm_s579fb7l5l6df));
                    GM_ST(uintptr_t, (uint8_t *)&t267 + 8, (uintptr_t)(2));
                    void * t268 = (void *)((uint8_t *)&F.l25);
                    gm_b0_1 t269 = gm_f_sig_uguln8a_s8bq5vr((void *)NULL, cx, NULL, t266, t267, t268);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb31:;
                {
                    uint8_t t270 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t271 = (uint8_t)(t270 == ((uint8_t)16ULL));
                    if (!t271) {
                        goto gm_lb32;
                    }
                    memmove(((uint8_t *)&F.l26), (((uint8_t *)&gm_l46) + 8), 48);
                    void * t272 = gm_l0;
                    gm_b16_8 t273;
                    GM_ST(void *, (uint8_t *)&t273, (void *)(gm_s7mhpbh399e5s));
                    GM_ST(uintptr_t, (uint8_t *)&t273 + 8, (uintptr_t)(3));
                    void * t274 = (void *)((uint8_t *)&F.l26);
                    gm_b0_1 t275 = gm_f_sig_uguln8a_s8bq5vr((void *)NULL, cx, NULL, t272, t273, t274);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb32:;
                {
                    uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t277 = (uint8_t)(t276 == ((uint8_t)17ULL));
                    if (!t277) {
                        goto gm_lb33;
                    }
                    uint32_t t278 = GM_LD(uint32_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l27 = t278;
                    gm_b16_8 t279 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l46) + 8) + 8));
                    gm_l28 = t279;
                    void * t280 = gm_l0;
                    void * t281 = GM_LD(void *, ((uint8_t *)t280));
                    uint32_t t282 = gm_l27;
                    gm_b16_8 t283 = gm_f_adt_name_h7mjik7(t281, t282);
                    gm_l29 = t283;
                    void * t284 = gm_l2;
                    gm_b16_8 t285 = gm_l29;
                    gm_b0_1 t286 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t284, t285);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                            uint8_t t288 = ((t287 == ((uint64_t)1ULL)));
                            if (!t288) {
                                goto gm_lb35;
                            }
                            gm_b16_8 t289 = gm_l29;
                            gm_b16_8 t290;
                            GM_ST(void *, (uint8_t *)&t290, (void *)(gm_sj21lfdl9q0t4));
                            GM_ST(uintptr_t, (uint8_t *)&t290 + 8, (uintptr_t)(5));
                            uint8_t t291 = gm_f_starts_with_6vvt01e(t289, t290);
                            if (!t291) {
                                goto gm_lb35;
                            }
                            {
                                {
                                    void * t292 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                    uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t293)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t293, gm_srcp2qdr7uqsmui, 120, 31);
                                    uint8_t t294 = GM_LD(uint8_t, ((((uint8_t *)t292) + (uintptr_t)((uint64_t)0ULL) * 40) + 0));
                                    uint8_t t295 = (uint8_t)(t294 == ((uint8_t)0ULL));
                                    if (!t295) {
                                        goto gm_lb37;
                                    }
                                    gm_t88rcucg1b7uk t296 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t292) + (uintptr_t)((uint64_t)0ULL) * 40) + 8));
                                    gm_l30 = t296;
                                    void * t297 = gm_l0;
                                    void * t298 = GM_LD(void *, ((uint8_t *)t297));
                                    uint32_t t299 = gm_l27;
                                    uint32_t t300 = gm_f_template_9o92cvv(t298, t299);
                                    uint32_t t301 = gm_l27;
                                    uint8_t t302 = ((t300 == t301));
                                    if (!t302) {
                                        goto gm_lb37;
                                    }
                                    void * t303 = gm_l0;
                                    gm_t88rcucg1b7uk t304 = gm_l30;
                                    gm_b0_1 t305 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t303, t304);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb36;
                                }
gm_lb37:;
                            }
gm_lb36:;
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
gm_lb35:;
                    }
gm_lb34:;
                    void * t306 = gm_l0;
                    gm_b16_8 t307 = gm_l28;
                    gm_b0_1 t308 = gm_f_args_881ap90_s8bq5vr((void *)NULL, cx, NULL, t306, t307);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb33:;
            }
            {
                {
                    uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t310 = (uint8_t)(t309 == ((uint8_t)18ULL));
                    if (!t310) {
                        goto gm_lb38;
                    }
                    gm_t88rcucg1b7uk t311 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                    gm_l31 = t311;
                    void * t312 = gm_l2;
                    gm_b16_8 t313;
                    GM_ST(void *, (uint8_t *)&t313, (void *)(gm_sfqmvjqk1sdmt));
                    GM_ST(uintptr_t, (uint8_t *)&t313 + 8, (uintptr_t)(5));
                    gm_b0_1 t314 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t312, t313);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t315 = gm_l0;
                    gm_t88rcucg1b7uk t316 = gm_l31;
                    gm_b0_1 t317 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t315, t316);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t318 = gm_l2;
                    gm_b0_1 t319 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t318, ((uint8_t)41ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb38:;
                {
                    uint8_t t320 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t321 = (uint8_t)(t320 == ((uint8_t)19ULL));
                    if (!t321) {
                        goto gm_lb39;
                    }
                    uint32_t t322 = GM_LD(uint32_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l32 = t322;
                    void * t323 = gm_l2;
                    void * t324 = gm_l0;
                    void * t325 = GM_LD(void *, ((uint8_t *)t324));
                    uint32_t t326 = gm_l32;
                    gm_b16_8 t327 = gm_f_param_name_rbnop5l(t325, t326);
                    gm_b0_1 t328 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t323, t327);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb39:;
                {
                    uint8_t t329 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t330 = (uint8_t)(t329 == ((uint8_t)20ULL));
                    if (!t330) {
                        goto gm_lb40;
                    }
                    gm_t88rcucg1b7uk t331 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                    gm_l33 = t331;
                    gm_t88rcucg1b7uk t332 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l34 = t332;
                    void * t333 = gm_l2;
                    gm_b0_1 t334 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t333, ((uint8_t)91ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t335 = gm_l0;
                    gm_t88rcucg1b7uk t336 = gm_l33;
                    gm_b0_1 t337 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t335, t336);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t338 = gm_l2;
                    gm_b0_1 t339 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t338, ((uint8_t)93ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t340 = gm_l0;
                    gm_t88rcucg1b7uk t341 = gm_l34;
                    gm_b0_1 t342 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t340, t341);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb40:;
                {
                    uint8_t t343 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t344 = (uint8_t)(t343 == ((uint8_t)22ULL));
                    if (!t344) {
                        goto gm_lb41;
                    }
                    gm_t9qkh0rsooc8d t345 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l46) + 8));
                    gm_l35 = t345;
                    gm_t88rcucg1b7uk t346 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l36 = t346;
                    gm_t88rcucg1b7uk t347 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 8));
                    gm_l37 = t347;
                    gm_t88rcucg1b7uk t348 = gm_l36;
                    gm_t88rcucg1b7uk t349 = gm_l37;
                    gm_tqsk8dt6ib3qq t350;
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t350 + 0), t348);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t350 + 4), t349);
                    gm_l38 = t350;
                    void * t351 = (void *)((uint8_t *)&gm_l38);
                    uint64_t t352 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t353;
                    GM_ST(void *, (uint8_t *)&t353, (void *)(((uint8_t *)t351 + (uintptr_t)((uint64_t)0ULL) * 4)));
                    GM_ST(uintptr_t, (uint8_t *)&t353 + 8, (uintptr_t)(t352));
                    gm_l39 = t353;
                    gm_l40 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t354 = gm_l40;
                            uint64_t t355 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                            uint8_t t356 = (t354 < t355);
                            if (!t356) {
                                goto gm_lb42;
                            }
                            {
                                uint64_t t357 = gm_l40;
                                void * t358 = GM_LD(void *, ((uint8_t *)&gm_l39));
                                uint64_t t359 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                uint64_t t360 = gm_l40;
                                gm_t88rcucg1b7uk t361 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t358) + (uintptr_t)t360 * 4));
                                gm_tlcm4lvu3g1a8 t362;
                                GM_ST(uint32_t, (uint8_t *)&t362 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t362 + 0), t357);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t362 + 8), t361);
                                gm_l52 = t362;
                                {
                                    {
                                        uint64_t t363 = GM_LD(uint64_t, ((uint8_t *)&gm_l52));
                                        gm_l41 = t363;
                                        gm_t88rcucg1b7uk t364 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l52) + 8));
                                        gm_l42 = t364;
                                        uint64_t t365 = gm_l41;
                                        uint8_t t366 = ((t365 == ((uint64_t)1ULL)));
                                        if (t366) {
                                            void * t367 = gm_l2;
                                            gm_t9qkh0rsooc8d t368 = gm_l35;
                                            gm_b16_8 t369 = gm_f_len_op_symbol_2qoiciu(t368);
                                            gm_tnpifv20irnph t370;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t370 + 0), t369);
                                            gm_b0_1 t371 = gm_f_write_m28h1lv_s8bq5vr((void *)NULL, cx, NULL, t367, t370);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t372 = gm_l0;
                                        void * t373 = GM_LD(void *, ((uint8_t *)t372));
                                        gm_t88rcucg1b7uk t374 = gm_l42;
                                        gm_f_kind_jcnt4hm((void *)&gm_l54, t373, GM_CONV(gm_csguankko4lmhd, t374));
                                        {
                                            {
                                                uint8_t t375 = GM_LD(uint8_t, (((uint8_t *)&gm_l54) + 0));
                                                uint8_t t376 = (uint8_t)(t375 == ((uint8_t)22ULL));
                                                if (!t376) {
                                                    goto gm_lb48;
                                                }
                                                gm_l53 = ((uint8_t)1);
                                                goto gm_lb47;
                                            }
gm_lb48:;
                                            {
                                                gm_l53 = ((uint8_t)0);
                                                goto gm_lb47;
                                            }
gm_lb49:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 140, 20);
                                        }
gm_lb47:;
                                        uint8_t t377 = gm_l53;
                                        if (t377) {
                                            void * t378 = gm_l2;
                                            gm_b0_1 t379 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t378, ((uint8_t)40ULL));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t380 = gm_l0;
                                            gm_t88rcucg1b7uk t381 = gm_l42;
                                            gm_b0_1 t382 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t380, t381);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t383 = gm_l2;
                                            gm_b0_1 t384 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t383, ((uint8_t)41ULL));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        } else {
                                            void * t385 = gm_l0;
                                            gm_t88rcucg1b7uk t386 = gm_l42;
                                            gm_b0_1 t387 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t385, t386);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb45;
                                    }
gm_lb46:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 138, 13);
                                }
gm_lb45:;
                            }
gm_lb44:;
                            uint64_t t388 = gm_l40;
                            uint64_t t389 = (uint64_t)((uint64_t)t388 + (uint64_t)((uint64_t)1ULL));
                            gm_l40 = t389;
                        }
                    }
gm_lb42:;
                    goto gm_lb1;
                }
gm_lb41:;
            }
            {
                {
                    uint8_t t390 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t391 = (uint8_t)(t390 == ((uint8_t)21ULL));
                    if (!t391) {
                        goto gm_lb50;
                    }
                    memmove(((uint8_t *)&gm_l43), (((uint8_t *)&gm_l46) + 8), 32);
                    void * t392 = gm_l0;
                    void * t393 = (void *)((uint8_t *)&gm_l43);
                    gm_b0_1 t394 = gm_f_key_fr74f0n_s8bq5vr((void *)NULL, cx, NULL, t392, t393);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb50:;
                {
                    uint8_t t395 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t396 = (uint8_t)(t395 == ((uint8_t)23ULL));
                    if (!t396) {
                        goto gm_lb51;
                    }
                    uint32_t t397 = GM_LD(uint32_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l44 = t397;
                    void * t398 = gm_l2;
                    void * t399 = gm_l0;
                    void * t400 = GM_LD(void *, ((uint8_t *)t399));
                    uint32_t t401 = gm_l44;
                    gm_b16_8 t402 = gm_f_computed_text_cgahd4q(t400, t401);
                    gm_b0_1 t403 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t398, t402);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb51:;
                {
                    uint8_t t404 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t405 = (uint8_t)(t404 == ((uint8_t)25ULL));
                    if (!t405) {
                        goto gm_lb52;
                    }
                    gm_tnpifv20irnph t406 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l46) + 8));
                    gm_l45 = t406;
                    void * t407 = gm_l0;
                    void * t408 = (void *)((uint8_t *)&gm_l45);
                    gm_b0_1 t409 = gm_f_effects_mg3vf2a_s8bq5vr((void *)NULL, cx, NULL, t407, t408);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb52:;
                {
                    uint8_t t410 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t411 = (uint8_t)(t410 == ((uint8_t)26ULL));
                    if (!t411) {
                        goto gm_lb53;
                    }
                    void * t412 = gm_l2;
                    gm_b16_8 t413;
                    GM_ST(void *, (uint8_t *)&t413, (void *)(gm_sic5vsema0r36));
                    GM_ST(uintptr_t, (uint8_t *)&t413 + 8, (uintptr_t)(7));
                    gm_b0_1 t414 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t412, t413);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb53:;
                {
                    uint8_t t415 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t416 = (uint8_t)(t415 == ((uint8_t)24ULL));
                    if (!t416) {
                        goto gm_lb54;
                    }
                    void * t417 = gm_l2;
                    gm_b16_8 t418;
                    GM_ST(void *, (uint8_t *)&t418, (void *)(gm_s4imhc4v1tf2p));
                    GM_ST(uintptr_t, (uint8_t *)&t418 + 8, (uintptr_t)(9));
                    gm_b0_1 t419 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t417, t418);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb54:;
                {
                    uint8_t t420 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t421 = (uint8_t)(t420 == ((uint8_t)27ULL));
                    if (!t421) {
                        goto gm_lb55;
                    }
                    void * t422 = gm_l2;
                    gm_b16_8 t423;
                    GM_ST(void *, (uint8_t *)&t423, (void *)(gm_scp1b2sk2nlmr));
                    GM_ST(uintptr_t, (uint8_t *)&t423 + 8, (uintptr_t)(7));
                    gm_b0_1 t424 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t422, t423);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb55:;
                gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 55, 5);
            }
        }
gm_lb1:;
    }
    {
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
__attribute__((aligned(4))) gm_b0_1 gm_f_components_dvsj2j9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_components_dvsj2j9 F;
    void * gm_l0; /* p */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    void * gm_l2; /* out */
    uint8_t gm_l3; /* signed */
    uint16_t gm_l4; /* bits */
    uint16_t gm_l5; /* bits */
    uint8_t gm_l6; /* c */
    gm_t88rcucg1b7uk gm_l7; /* t */
    uint8_t gm_l8; /* c */
    gm_t88rcucg1b7uk gm_l9; /* t */
    uint8_t gm_l10; /* c */
    gm_t88rcucg1b7uk gm_l11; /* t */
    uint64_t gm_l12; /* len */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_tnnjeerolos0a gm_l14; /* kind */
    gm_t88rcucg1b7uk gm_l15; /* e */
    gm_b16_8 gm_l16; /* elems */
    gm_b16_8 gm_l17; /* names */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    gm_t88rcucg1b7uk gm_l21; /* t */
    gm_t88rcucg1b7uk gm_l22; /* t */
    gm_t88rcucg1b7uk gm_l23; /* err */
    gm_t88rcucg1b7uk gm_l24; /* ok */
    uint32_t gm_l27; /* id */
    gm_b16_8 gm_l28; /* args */
    gm_b16_8 gm_l29; /* name */
    gm_t88rcucg1b7uk gm_l30; /* t */
    gm_t88rcucg1b7uk gm_l31; /* t */
    uint32_t gm_l32; /* id */
    gm_t88rcucg1b7uk gm_l33; /* len */
    gm_t88rcucg1b7uk gm_l34; /* elem */
    gm_t9qkh0rsooc8d gm_l35; /* op */
    gm_t88rcucg1b7uk gm_l36; /* lhs */
    gm_t88rcucg1b7uk gm_l37; /* rhs */
    gm_tqsk8dt6ib3qq gm_l38; /* <temporary array> */
    gm_b16_8 gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* i */
    gm_t88rcucg1b7uk gm_l42; /* t */
    gm_t428ue2u3hf5g gm_l43; /* k */
    uint32_t gm_l44; /* id */
    gm_tnpifv20irnph gm_l45; /* set */
    GM_STACK_CHECK(&F, 2549u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tlehlk3mrhb8h gm_l46;
    gm_b16_8 gm_l47;
    gm_b16_8 gm_l48;
    gm_b16_8 gm_l49;
    gm_b16_8 gm_l50;
    gm_tlcm4lvu3g1a8 gm_l51;
    gm_tlcm4lvu3g1a8 gm_l52;
    uint8_t gm_l53;
    gm_tlehlk3mrhb8h gm_l54;
    {
        void * t57 = gm_l0;
        void * t58 = GM_LD(void *, (((uint8_t *)t57) + 8));
        gm_l2 = t58;
        void * t59 = gm_l0;
        void * t60 = GM_LD(void *, ((uint8_t *)t59));
        gm_t88rcucg1b7uk t61 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l46, t60, GM_CONV(gm_csguankko4lmhd, t61));
        {
            {
                {
                    uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t63 = (uint8_t)(t62 == ((uint8_t)0ULL));
                    if (!t63) {
                        goto gm_lb2;
                    }
                    uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l3 = t64;
                    uint16_t t65 = GM_LD(uint16_t, ((((uint8_t *)&gm_l46) + 8) + 2));
                    gm_l4 = t65;
                    void * t66 = gm_l2;
                    uint8_t t67 = gm_l3;
                    if (t67) {
                        gm_b16_8 t68;
                        GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sitlbs33jqqal));
                        GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(1));
                        gm_l47 = t68;
                    } else {
                        gm_b16_8 t69;
                        GM_ST(void *, (uint8_t *)&t69, (void *)(gm_s0m9d22aen6f8));
                        GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(1));
                        gm_l47 = t69;
                    }
                    gm_b16_8 t70 = gm_l47;
                    uint16_t t71 = gm_l4;
                    gm_tvaas22dl64e0 t72;
                    GM_ST(uint16_t, (uint8_t *)&t72 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&t72 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t72 + 0), t70);
                    GM_ST(uint16_t, ((uint8_t *)&t72 + 16), t71);
                    gm_b0_1 t73 = gm_f_write_8gmb252_sso7d0d((void *)NULL, cx, NULL, t66, &t72);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t75 = (uint8_t)(t74 == ((uint8_t)1ULL));
                    if (!t75) {
                        goto gm_lb3;
                    }
                    void * t76 = gm_l2;
                    gm_b16_8 t77;
                    GM_ST(void *, (uint8_t *)&t77, (void *)(gm_s6groq37ram3h));
                    GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(5));
                    gm_b0_1 t78 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t76, t77);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)2ULL));
                    if (!t80) {
                        goto gm_lb4;
                    }
                    void * t81 = gm_l2;
                    gm_b16_8 t82;
                    GM_ST(void *, (uint8_t *)&t82, (void *)(gm_s0i3i86nphpsh));
                    GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(5));
                    gm_b0_1 t83 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t81, t82);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb4:;
                {
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)3ULL));
                    if (!t85) {
                        goto gm_lb5;
                    }
                    uint16_t t86 = GM_LD(uint16_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l5 = t86;
                    void * t87 = gm_l2;
                    uint16_t t88 = gm_l5;
                    gm_tu0pangbbaeec t89;
                    GM_ST(uint16_t, ((uint8_t *)&t89 + 0), t88);
                    gm_b0_1 t90 = gm_f_write_0f0dp07_sso7d0d((void *)NULL, cx, NULL, t87, t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)4ULL));
                    if (!t92) {
                        goto gm_lb6;
                    }
                    void * t93 = gm_l2;
                    gm_b16_8 t94;
                    GM_ST(void *, (uint8_t *)&t94, (void *)(gm_s929lennfd3g6));
                    GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(4));
                    gm_b0_1 t95 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t93, t94);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t97 = (uint8_t)(t96 == ((uint8_t)5ULL));
                    if (!t97) {
                        goto gm_lb7;
                    }
                    void * t98 = gm_l2;
                    gm_b16_8 t99;
                    GM_ST(void *, (uint8_t *)&t99, (void *)(gm_s3cv29r83pgn4));
                    GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(5));
                    gm_b0_1 t100 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t98, t99);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t102 = (uint8_t)(t101 == ((uint8_t)6ULL));
                    if (!t102) {
                        goto gm_lb8;
                    }
                    void * t103 = gm_l2;
                    gm_b16_8 t104;
                    GM_ST(void *, (uint8_t *)&t104, (void *)(gm_s2737i1iq57nf));
                    GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(4));
                    gm_b0_1 t105 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t103, t104);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t107 = (uint8_t)(t106 == ((uint8_t)7ULL));
                    if (!t107) {
                        goto gm_lb9;
                    }
                    void * t108 = gm_l2;
                    gm_b16_8 t109;
                    GM_ST(void *, (uint8_t *)&t109, (void *)(gm_slolcr6ikvg33));
                    GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(6));
                    gm_b0_1 t110 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t108, t109);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t112 = (uint8_t)(t111 == ((uint8_t)8ULL));
                    if (!t112) {
                        goto gm_lb10;
                    }
                    uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l6 = t113;
                    gm_t88rcucg1b7uk t114 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l7 = t114;
                    void * t115 = gm_l2;
                    uint8_t t116 = gm_l6;
                    if (t116) {
                        gm_b16_8 t117;
                        GM_ST(void *, (uint8_t *)&t117, (void *)(gm_sm337p11h7spc));
                        GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(7));
                        gm_l48 = t117;
                    } else {
                        gm_b16_8 t118;
                        GM_ST(void *, (uint8_t *)&t118, (void *)(gm_srs1vrn2uaams));
                        GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(1));
                        gm_l48 = t118;
                    }
                    gm_b16_8 t119 = gm_l48;
                    gm_b0_1 t120 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t115, t119);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t121 = gm_l0;
                    gm_t88rcucg1b7uk t122 = gm_l7;
                    gm_b0_1 t123 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t121, t122);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb10:;
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)9ULL));
                    if (!t125) {
                        goto gm_lb11;
                    }
                    uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l8 = t126;
                    gm_t88rcucg1b7uk t127 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l9 = t127;
                    void * t128 = gm_l2;
                    uint8_t t129 = gm_l8;
                    if (t129) {
                        gm_b16_8 t130;
                        GM_ST(void *, (uint8_t *)&t130, (void *)(gm_s1rqgg2ibsis6));
                        GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(9));
                        gm_l49 = t130;
                    } else {
                        gm_b16_8 t131;
                        GM_ST(void *, (uint8_t *)&t131, (void *)(gm_sfif278eeflhm));
                        GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(3));
                        gm_l49 = t131;
                    }
                    gm_b16_8 t132 = gm_l49;
                    gm_b0_1 t133 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t128, t132);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t134 = gm_l0;
                    gm_t88rcucg1b7uk t135 = gm_l9;
                    gm_b0_1 t136 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t134, t135);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t138 = (uint8_t)(t137 == ((uint8_t)10ULL));
                    if (!t138) {
                        goto gm_lb12;
                    }
                    uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l10 = t139;
                    gm_t88rcucg1b7uk t140 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l11 = t140;
                    {
                        {
                            uint8_t t141 = gm_l10;
                            if (!t141) {
                                goto gm_lb14;
                            }
                            {
                                void * t142 = gm_l0;
                                void * t143 = GM_LD(void *, ((uint8_t *)t142));
                                gm_t88rcucg1b7uk t144 = gm_l11;
                                gm_tlehlk3mrhb8h t145;
                                gm_f_kind_jcnt4hm((void *)&t145, t143, GM_CONV(gm_csguankko4lmhd, t144));
                                gm_tjcj4j2gbh6c8 t146;
                                GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)0));
                                GM_ST(uint16_t, ((uint8_t *)&t146 + 2), ((uint16_t)8ULL));
                                uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&t145) + 0));
                                uint8_t t148 = (uint8_t)(t147 == ((uint8_t)0ULL));
                                if (t148) {
                                    gm_tjcj4j2gbh6c8 t149 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t145) + 8));
                                    t148 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t149), ((uint8_t *)&t146));
                                }
                                uint8_t t150 = (uint8_t)(t148);
                                if (!t150) {
                                    goto gm_lb14;
                                }
                            }
                            void * t151 = gm_l2;
                            gm_b16_8 t152;
                            GM_ST(void *, (uint8_t *)&t152, (void *)(gm_s0iqiubfm7e7e));
                            GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(6));
                            gm_b0_1 t153 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t151, t152);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb13;
                        }
gm_lb14:;
                        void * t154 = gm_l2;
                        uint8_t t155 = gm_l10;
                        if (t155) {
                            gm_b16_8 t156;
                            GM_ST(void *, (uint8_t *)&t156, (void *)(gm_shsv7bl83q04d));
                            GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(8));
                            gm_l50 = t156;
                        } else {
                            gm_b16_8 t157;
                            GM_ST(void *, (uint8_t *)&t157, (void *)(gm_s3ndsddjcvskd));
                            GM_ST(uintptr_t, (uint8_t *)&t157 + 8, (uintptr_t)(2));
                            gm_l50 = t157;
                        }
                        gm_b16_8 t158 = gm_l50;
                        gm_b0_1 t159 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t154, t158);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t160 = gm_l0;
                        gm_t88rcucg1b7uk t161 = gm_l11;
                        gm_b0_1 t162 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t160, t161);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb13:;
                    goto gm_lb1;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t164 = (uint8_t)(t163 == ((uint8_t)11ULL));
                    if (!t164) {
                        goto gm_lb15;
                    }
                    uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l12 = t165;
                    gm_t88rcucg1b7uk t166 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 8));
                    gm_l13 = t166;
                    gm_tnnjeerolos0a t167 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l46) + 8) + 12));
                    gm_l14 = t167;
                    {
                        {
                            uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t169 = (uint8_t)(t168 == ((uint8_t)1ULL));
                            if (!t169) {
                                goto gm_lb17;
                            }
                            gm_t88rcucg1b7uk t170 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l14) + 4));
                            gm_l15 = t170;
                            void * t171 = gm_l2;
                            gm_b0_1 t172 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t171, ((uint8_t)91ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t173 = gm_l0;
                            gm_t88rcucg1b7uk t174 = gm_l15;
                            gm_b0_1 t175 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t173, t174);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t176 = gm_l2;
                            gm_b0_1 t177 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t176, ((uint8_t)93ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t179 = (uint8_t)(t178 == ((uint8_t)2ULL));
                            if (!t179) {
                                goto gm_lb18;
                            }
                            void * t180 = gm_l2;
                            uint64_t t181 = gm_l12;
                            gm_t4ce0jd3tdro4 t182;
                            GM_ST(uint64_t, ((uint8_t *)&t182 + 0), t181);
                            gm_b0_1 t183 = gm_f_write_n5e95le_sso7d0d((void *)NULL, cx, NULL, t180, t182);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb18:;
                        {
                            uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t185 = (uint8_t)(t184 == ((uint8_t)3ULL));
                            if (!t185) {
                                goto gm_lb19;
                            }
                            void * t186 = gm_l2;
                            uint64_t t187 = gm_l12;
                            gm_t4ce0jd3tdro4 t188;
                            GM_ST(uint64_t, ((uint8_t *)&t188 + 0), t187);
                            gm_b0_1 t189 = gm_f_write_2q6gmep_sso7d0d((void *)NULL, cx, NULL, t186, t188);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb19:;
                        {
                            uint8_t t190 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                            uint8_t t191 = (uint8_t)(t190 == ((uint8_t)0ULL));
                            if (!t191) {
                                goto gm_lb20;
                            }
                            void * t192 = gm_l2;
                            uint64_t t193 = gm_l12;
                            gm_t4ce0jd3tdro4 t194;
                            GM_ST(uint64_t, ((uint8_t *)&t194 + 0), t193);
                            gm_b0_1 t195 = gm_f_write_u50pgu2_sso7d0d((void *)NULL, cx, NULL, t192, t194);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb16;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 81, 13);
                    }
gm_lb16:;
                    void * t196 = gm_l0;
                    gm_t88rcucg1b7uk t197 = gm_l13;
                    gm_b0_1 t198 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t196, t197);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t200 = (uint8_t)(t199 == ((uint8_t)12ULL));
                    if (!t200) {
                        goto gm_lb21;
                    }
                    gm_b16_8 t201 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l46) + 8));
                    gm_l16 = t201;
                    gm_b16_8 t202 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l46) + 8) + 16));
                    gm_l17 = t202;
                    void * t203 = gm_l2;
                    gm_b0_1 t204 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t203, ((uint8_t)40ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t205 = gm_l16;
                    gm_l18 = t205;
                    gm_l19 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t206 = gm_l19;
                            uint64_t t207 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                            uint8_t t208 = (t206 < t207);
                            if (!t208) {
                                goto gm_lb22;
                            }
                            {
                                uint64_t t209 = gm_l19;
                                void * t210 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                uint64_t t211 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                uint64_t t212 = gm_l19;
                                gm_t88rcucg1b7uk t213 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t210) + (uintptr_t)t212 * 4));
                                gm_tlcm4lvu3g1a8 t214;
                                GM_ST(uint32_t, (uint8_t *)&t214 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t214 + 0), t209);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t214 + 8), t213);
                                gm_l51 = t214;
                                {
                                    {
                                        uint64_t t215 = GM_LD(uint64_t, ((uint8_t *)&gm_l51));
                                        gm_l20 = t215;
                                        gm_t88rcucg1b7uk t216 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l51) + 8));
                                        gm_l21 = t216;
                                        uint64_t t217 = gm_l20;
                                        uint8_t t218 = (t217 > ((uint64_t)0ULL));
                                        if (t218) {
                                            void * t219 = gm_l2;
                                            gm_b16_8 t220;
                                            GM_ST(void *, (uint8_t *)&t220, (void *)(gm_sg5gdnrith2i6));
                                            GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(2));
                                            gm_b0_1 t221 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t219, t220);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint64_t t222 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                        uint8_t t223 = (t222 > ((uint64_t)0ULL));
                                        if (t223) {
                                            void * t224 = gm_l2;
                                            void * t225 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                            uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                            uint64_t t227 = gm_l20;
                                            if ((uintptr_t)t227 >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)t227, t226, gm_srcp2qdr7uqsmui, 97, 54);
                                            gm_b16_8 t228 = GM_LD(gm_b16_8, (((uint8_t *)t225) + (uintptr_t)t227 * 16));
                                            gm_tnpifv20irnph t229;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t229 + 0), t228);
                                            gm_b0_1 t230 = gm_f_write_g9nufph_sso7d0d((void *)NULL, cx, NULL, t224, t229);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t231 = gm_l0;
                                        gm_t88rcucg1b7uk t232 = gm_l21;
                                        gm_b0_1 t233 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t231, t232);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb25;
                                    }
gm_lb26:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 95, 13);
                                }
gm_lb25:;
                            }
gm_lb24:;
                            uint64_t t234 = gm_l19;
                            uint64_t t235 = (uint64_t)((uint64_t)t234 + (uint64_t)((uint64_t)1ULL));
                            gm_l19 = t235;
                        }
                    }
gm_lb22:;
                    {
                        {
                            uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t237 = ((t236 == ((uint64_t)1ULL)));
                            if (!t237) {
                                goto gm_lb28;
                            }
                            uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint8_t t239 = ((t238 == ((uint64_t)0ULL)));
                            if (!t239) {
                                goto gm_lb28;
                            }
                            void * t240 = gm_l2;
                            gm_b0_1 t241 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t240, ((uint8_t)44ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb27;
                        }
gm_lb28:;
                    }
gm_lb27:;
                    void * t242 = gm_l2;
                    gm_b0_1 t243 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t242, ((uint8_t)41ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t245 = (uint8_t)(t244 == ((uint8_t)13ULL));
                    if (!t245) {
                        goto gm_lb29;
                    }
                    gm_t88rcucg1b7uk t246 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                    gm_l22 = t246;
                    void * t247 = gm_l2;
                    gm_b0_1 t248 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t247, ((uint8_t)63ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t249 = gm_l0;
                    gm_t88rcucg1b7uk t250 = gm_l22;
                    gm_b0_1 t251 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t249, t250);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb29:;
                {
                    uint8_t t252 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t253 = (uint8_t)(t252 == ((uint8_t)14ULL));
                    if (!t253) {
                        goto gm_lb30;
                    }
                    gm_t88rcucg1b7uk t254 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                    gm_l23 = t254;
                    gm_t88rcucg1b7uk t255 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l24 = t255;
                    void * t256 = gm_l0;
                    gm_t88rcucg1b7uk t257 = gm_l23;
                    gm_b0_1 t258 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t256, t257);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t259 = gm_l2;
                    gm_b0_1 t260 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t259, ((uint8_t)33ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t261 = gm_l0;
                    gm_t88rcucg1b7uk t262 = gm_l24;
                    gm_b0_1 t263 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t261, t262);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb30:;
                {
                    uint8_t t264 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t265 = (uint8_t)(t264 == ((uint8_t)15ULL));
                    if (!t265) {
                        goto gm_lb31;
                    }
                    memmove(((uint8_t *)&F.l25), (((uint8_t *)&gm_l46) + 8), 48);
                    void * t266 = gm_l0;
                    gm_b16_8 t267;
                    GM_ST(void *, (uint8_t *)&t267, (void *)(gm_s579fb7l5l6df));
                    GM_ST(uintptr_t, (uint8_t *)&t267 + 8, (uintptr_t)(2));
                    void * t268 = (void *)((uint8_t *)&F.l25);
                    gm_b0_1 t269 = gm_f_sig_uguln8a_sso7d0d((void *)NULL, cx, NULL, t266, t267, t268);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb31:;
                {
                    uint8_t t270 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t271 = (uint8_t)(t270 == ((uint8_t)16ULL));
                    if (!t271) {
                        goto gm_lb32;
                    }
                    memmove(((uint8_t *)&F.l26), (((uint8_t *)&gm_l46) + 8), 48);
                    void * t272 = gm_l0;
                    gm_b16_8 t273;
                    GM_ST(void *, (uint8_t *)&t273, (void *)(gm_s7mhpbh399e5s));
                    GM_ST(uintptr_t, (uint8_t *)&t273 + 8, (uintptr_t)(3));
                    void * t274 = (void *)((uint8_t *)&F.l26);
                    gm_b0_1 t275 = gm_f_sig_uguln8a_sso7d0d((void *)NULL, cx, NULL, t272, t273, t274);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb32:;
                {
                    uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t277 = (uint8_t)(t276 == ((uint8_t)17ULL));
                    if (!t277) {
                        goto gm_lb33;
                    }
                    uint32_t t278 = GM_LD(uint32_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l27 = t278;
                    gm_b16_8 t279 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l46) + 8) + 8));
                    gm_l28 = t279;
                    void * t280 = gm_l0;
                    void * t281 = GM_LD(void *, ((uint8_t *)t280));
                    uint32_t t282 = gm_l27;
                    gm_b16_8 t283 = gm_f_adt_name_h7mjik7(t281, t282);
                    gm_l29 = t283;
                    void * t284 = gm_l2;
                    gm_b16_8 t285 = gm_l29;
                    gm_b0_1 t286 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t284, t285);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                            uint8_t t288 = ((t287 == ((uint64_t)1ULL)));
                            if (!t288) {
                                goto gm_lb35;
                            }
                            gm_b16_8 t289 = gm_l29;
                            gm_b16_8 t290;
                            GM_ST(void *, (uint8_t *)&t290, (void *)(gm_sj21lfdl9q0t4));
                            GM_ST(uintptr_t, (uint8_t *)&t290 + 8, (uintptr_t)(5));
                            uint8_t t291 = gm_f_starts_with_6vvt01e(t289, t290);
                            if (!t291) {
                                goto gm_lb35;
                            }
                            {
                                {
                                    void * t292 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                    uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t293)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t293, gm_srcp2qdr7uqsmui, 120, 31);
                                    uint8_t t294 = GM_LD(uint8_t, ((((uint8_t *)t292) + (uintptr_t)((uint64_t)0ULL) * 40) + 0));
                                    uint8_t t295 = (uint8_t)(t294 == ((uint8_t)0ULL));
                                    if (!t295) {
                                        goto gm_lb37;
                                    }
                                    gm_t88rcucg1b7uk t296 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t292) + (uintptr_t)((uint64_t)0ULL) * 40) + 8));
                                    gm_l30 = t296;
                                    void * t297 = gm_l0;
                                    void * t298 = GM_LD(void *, ((uint8_t *)t297));
                                    uint32_t t299 = gm_l27;
                                    uint32_t t300 = gm_f_template_9o92cvv(t298, t299);
                                    uint32_t t301 = gm_l27;
                                    uint8_t t302 = ((t300 == t301));
                                    if (!t302) {
                                        goto gm_lb37;
                                    }
                                    void * t303 = gm_l0;
                                    gm_t88rcucg1b7uk t304 = gm_l30;
                                    gm_b0_1 t305 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t303, t304);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb36;
                                }
gm_lb37:;
                            }
gm_lb36:;
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
gm_lb35:;
                    }
gm_lb34:;
                    void * t306 = gm_l0;
                    gm_b16_8 t307 = gm_l28;
                    gm_b0_1 t308 = gm_f_args_881ap90_sso7d0d((void *)NULL, cx, NULL, t306, t307);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb33:;
            }
            {
                {
                    uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t310 = (uint8_t)(t309 == ((uint8_t)18ULL));
                    if (!t310) {
                        goto gm_lb38;
                    }
                    gm_t88rcucg1b7uk t311 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                    gm_l31 = t311;
                    void * t312 = gm_l2;
                    gm_b16_8 t313;
                    GM_ST(void *, (uint8_t *)&t313, (void *)(gm_sfqmvjqk1sdmt));
                    GM_ST(uintptr_t, (uint8_t *)&t313 + 8, (uintptr_t)(5));
                    gm_b0_1 t314 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t312, t313);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t315 = gm_l0;
                    gm_t88rcucg1b7uk t316 = gm_l31;
                    gm_b0_1 t317 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t315, t316);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t318 = gm_l2;
                    gm_b0_1 t319 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t318, ((uint8_t)41ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb38:;
                {
                    uint8_t t320 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t321 = (uint8_t)(t320 == ((uint8_t)19ULL));
                    if (!t321) {
                        goto gm_lb39;
                    }
                    uint32_t t322 = GM_LD(uint32_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l32 = t322;
                    void * t323 = gm_l2;
                    void * t324 = gm_l0;
                    void * t325 = GM_LD(void *, ((uint8_t *)t324));
                    uint32_t t326 = gm_l32;
                    gm_b16_8 t327 = gm_f_param_name_rbnop5l(t325, t326);
                    gm_b0_1 t328 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t323, t327);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb39:;
                {
                    uint8_t t329 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t330 = (uint8_t)(t329 == ((uint8_t)20ULL));
                    if (!t330) {
                        goto gm_lb40;
                    }
                    gm_t88rcucg1b7uk t331 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                    gm_l33 = t331;
                    gm_t88rcucg1b7uk t332 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l34 = t332;
                    void * t333 = gm_l2;
                    gm_b0_1 t334 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t333, ((uint8_t)91ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t335 = gm_l0;
                    gm_t88rcucg1b7uk t336 = gm_l33;
                    gm_b0_1 t337 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t335, t336);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t338 = gm_l2;
                    gm_b0_1 t339 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t338, ((uint8_t)93ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t340 = gm_l0;
                    gm_t88rcucg1b7uk t341 = gm_l34;
                    gm_b0_1 t342 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t340, t341);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb40:;
                {
                    uint8_t t343 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t344 = (uint8_t)(t343 == ((uint8_t)22ULL));
                    if (!t344) {
                        goto gm_lb41;
                    }
                    gm_t9qkh0rsooc8d t345 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l46) + 8));
                    gm_l35 = t345;
                    gm_t88rcucg1b7uk t346 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 4));
                    gm_l36 = t346;
                    gm_t88rcucg1b7uk t347 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l46) + 8) + 8));
                    gm_l37 = t347;
                    gm_t88rcucg1b7uk t348 = gm_l36;
                    gm_t88rcucg1b7uk t349 = gm_l37;
                    gm_tqsk8dt6ib3qq t350;
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t350 + 0), t348);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t350 + 4), t349);
                    gm_l38 = t350;
                    void * t351 = (void *)((uint8_t *)&gm_l38);
                    uint64_t t352 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t353;
                    GM_ST(void *, (uint8_t *)&t353, (void *)(((uint8_t *)t351 + (uintptr_t)((uint64_t)0ULL) * 4)));
                    GM_ST(uintptr_t, (uint8_t *)&t353 + 8, (uintptr_t)(t352));
                    gm_l39 = t353;
                    gm_l40 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t354 = gm_l40;
                            uint64_t t355 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                            uint8_t t356 = (t354 < t355);
                            if (!t356) {
                                goto gm_lb42;
                            }
                            {
                                uint64_t t357 = gm_l40;
                                void * t358 = GM_LD(void *, ((uint8_t *)&gm_l39));
                                uint64_t t359 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                uint64_t t360 = gm_l40;
                                gm_t88rcucg1b7uk t361 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t358) + (uintptr_t)t360 * 4));
                                gm_tlcm4lvu3g1a8 t362;
                                GM_ST(uint32_t, (uint8_t *)&t362 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t362 + 0), t357);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t362 + 8), t361);
                                gm_l52 = t362;
                                {
                                    {
                                        uint64_t t363 = GM_LD(uint64_t, ((uint8_t *)&gm_l52));
                                        gm_l41 = t363;
                                        gm_t88rcucg1b7uk t364 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l52) + 8));
                                        gm_l42 = t364;
                                        uint64_t t365 = gm_l41;
                                        uint8_t t366 = ((t365 == ((uint64_t)1ULL)));
                                        if (t366) {
                                            void * t367 = gm_l2;
                                            gm_t9qkh0rsooc8d t368 = gm_l35;
                                            gm_b16_8 t369 = gm_f_len_op_symbol_2qoiciu(t368);
                                            gm_tnpifv20irnph t370;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t370 + 0), t369);
                                            gm_b0_1 t371 = gm_f_write_m28h1lv_sso7d0d((void *)NULL, cx, NULL, t367, t370);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t372 = gm_l0;
                                        void * t373 = GM_LD(void *, ((uint8_t *)t372));
                                        gm_t88rcucg1b7uk t374 = gm_l42;
                                        gm_f_kind_jcnt4hm((void *)&gm_l54, t373, GM_CONV(gm_csguankko4lmhd, t374));
                                        {
                                            {
                                                uint8_t t375 = GM_LD(uint8_t, (((uint8_t *)&gm_l54) + 0));
                                                uint8_t t376 = (uint8_t)(t375 == ((uint8_t)22ULL));
                                                if (!t376) {
                                                    goto gm_lb48;
                                                }
                                                gm_l53 = ((uint8_t)1);
                                                goto gm_lb47;
                                            }
gm_lb48:;
                                            {
                                                gm_l53 = ((uint8_t)0);
                                                goto gm_lb47;
                                            }
gm_lb49:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 140, 20);
                                        }
gm_lb47:;
                                        uint8_t t377 = gm_l53;
                                        if (t377) {
                                            void * t378 = gm_l2;
                                            gm_b0_1 t379 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t378, ((uint8_t)40ULL));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t380 = gm_l0;
                                            gm_t88rcucg1b7uk t381 = gm_l42;
                                            gm_b0_1 t382 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t380, t381);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t383 = gm_l2;
                                            gm_b0_1 t384 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t383, ((uint8_t)41ULL));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        } else {
                                            void * t385 = gm_l0;
                                            gm_t88rcucg1b7uk t386 = gm_l42;
                                            gm_b0_1 t387 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t385, t386);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb45;
                                    }
gm_lb46:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 138, 13);
                                }
gm_lb45:;
                            }
gm_lb44:;
                            uint64_t t388 = gm_l40;
                            uint64_t t389 = (uint64_t)((uint64_t)t388 + (uint64_t)((uint64_t)1ULL));
                            gm_l40 = t389;
                        }
                    }
gm_lb42:;
                    goto gm_lb1;
                }
gm_lb41:;
            }
            {
                {
                    uint8_t t390 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t391 = (uint8_t)(t390 == ((uint8_t)21ULL));
                    if (!t391) {
                        goto gm_lb50;
                    }
                    memmove(((uint8_t *)&gm_l43), (((uint8_t *)&gm_l46) + 8), 32);
                    void * t392 = gm_l0;
                    void * t393 = (void *)((uint8_t *)&gm_l43);
                    gm_b0_1 t394 = gm_f_key_fr74f0n_sso7d0d((void *)NULL, cx, NULL, t392, t393);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb50:;
                {
                    uint8_t t395 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t396 = (uint8_t)(t395 == ((uint8_t)23ULL));
                    if (!t396) {
                        goto gm_lb51;
                    }
                    uint32_t t397 = GM_LD(uint32_t, (((uint8_t *)&gm_l46) + 8));
                    gm_l44 = t397;
                    void * t398 = gm_l2;
                    void * t399 = gm_l0;
                    void * t400 = GM_LD(void *, ((uint8_t *)t399));
                    uint32_t t401 = gm_l44;
                    gm_b16_8 t402 = gm_f_computed_text_cgahd4q(t400, t401);
                    gm_b0_1 t403 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t398, t402);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb51:;
                {
                    uint8_t t404 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t405 = (uint8_t)(t404 == ((uint8_t)25ULL));
                    if (!t405) {
                        goto gm_lb52;
                    }
                    gm_tnpifv20irnph t406 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l46) + 8));
                    gm_l45 = t406;
                    void * t407 = gm_l0;
                    void * t408 = (void *)((uint8_t *)&gm_l45);
                    gm_b0_1 t409 = gm_f_effects_mg3vf2a_sso7d0d((void *)NULL, cx, NULL, t407, t408);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb52:;
                {
                    uint8_t t410 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t411 = (uint8_t)(t410 == ((uint8_t)26ULL));
                    if (!t411) {
                        goto gm_lb53;
                    }
                    void * t412 = gm_l2;
                    gm_b16_8 t413;
                    GM_ST(void *, (uint8_t *)&t413, (void *)(gm_sic5vsema0r36));
                    GM_ST(uintptr_t, (uint8_t *)&t413 + 8, (uintptr_t)(7));
                    gm_b0_1 t414 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t412, t413);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb53:;
                {
                    uint8_t t415 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t416 = (uint8_t)(t415 == ((uint8_t)24ULL));
                    if (!t416) {
                        goto gm_lb54;
                    }
                    void * t417 = gm_l2;
                    gm_b16_8 t418;
                    GM_ST(void *, (uint8_t *)&t418, (void *)(gm_s4imhc4v1tf2p));
                    GM_ST(uintptr_t, (uint8_t *)&t418 + 8, (uintptr_t)(9));
                    gm_b0_1 t419 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t417, t418);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb54:;
                {
                    uint8_t t420 = GM_LD(uint8_t, (((uint8_t *)&gm_l46) + 0));
                    uint8_t t421 = (uint8_t)(t420 == ((uint8_t)27ULL));
                    if (!t421) {
                        goto gm_lb55;
                    }
                    void * t422 = gm_l2;
                    gm_b16_8 t423;
                    GM_ST(void *, (uint8_t *)&t423, (void *)(gm_scp1b2sk2nlmr));
                    GM_ST(uintptr_t, (uint8_t *)&t423 + 8, (uintptr_t)(7));
                    gm_b0_1 t424 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t422, t423);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb55:;
                gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 55, 5);
            }
        }
gm_lb1:;
    }
    {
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_effect_ref_6sjtehp F;
    void * gm_l0; /* p */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t6 = gm_l1;
            uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)t6));
            uint8_t t8 = ((t7 == ((uint32_t)0ULL)));
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = gm_l1;
            uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
            uint8_t t11 = (t10 > ((uint64_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            {
                {
                    void * t12 = gm_l1;
                    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 8));
                    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t14, gm_srcp2qdr7uqsmui, 191, 23);
                    uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 40) + 0));
                    uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
                    if (!t16) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 40) + 8));
                    gm_l2 = t17;
                    void * t18 = gm_l0;
                    gm_t88rcucg1b7uk t19 = gm_l2;
                    gm_b0_1 t20 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t18, t19);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, (((uint8_t *)t21) + 8));
    void * t23 = gm_l0;
    void * t24 = GM_LD(void *, ((uint8_t *)t23));
    void * t25 = gm_l1;
    uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)t25));
    gm_b16_8 t27 = gm_f_effect_name_prpp0ip(t24, t26);
    gm_b0_1 t28 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t22, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t29 = gm_l0;
    void * t30 = gm_l1;
    gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 8));
    gm_b0_1 t32 = gm_f_args_881ap90((void *)NULL, cx, NULL, t29, t31);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_effect_ref_6sjtehp F;
    void * gm_l0; /* p */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t6 = gm_l1;
            uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)t6));
            uint8_t t8 = ((t7 == ((uint32_t)0ULL)));
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = gm_l1;
            uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
            uint8_t t11 = (t10 > ((uint64_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            {
                {
                    void * t12 = gm_l1;
                    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 8));
                    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t14, gm_srcp2qdr7uqsmui, 191, 23);
                    uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 40) + 0));
                    uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
                    if (!t16) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 40) + 8));
                    gm_l2 = t17;
                    void * t18 = gm_l0;
                    gm_t88rcucg1b7uk t19 = gm_l2;
                    gm_b0_1 t20 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t18, t19);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, (((uint8_t *)t21) + 8));
    void * t23 = gm_l0;
    void * t24 = GM_LD(void *, ((uint8_t *)t23));
    void * t25 = gm_l1;
    uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)t25));
    gm_b16_8 t27 = gm_f_effect_name_prpp0ip(t24, t26);
    gm_b0_1 t28 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t22, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t29 = gm_l0;
    void * t30 = gm_l1;
    gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 8));
    gm_b0_1 t32 = gm_f_args_881ap90_s8bq5vr((void *)NULL, cx, NULL, t29, t31);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_effect_ref_6sjtehp F;
    void * gm_l0; /* p */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t6 = gm_l1;
            uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)t6));
            uint8_t t8 = ((t7 == ((uint32_t)0ULL)));
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = gm_l1;
            uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
            uint8_t t11 = (t10 > ((uint64_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            {
                {
                    void * t12 = gm_l1;
                    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 8));
                    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t14, gm_srcp2qdr7uqsmui, 191, 23);
                    uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 40) + 0));
                    uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
                    if (!t16) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 40) + 8));
                    gm_l2 = t17;
                    void * t18 = gm_l0;
                    gm_t88rcucg1b7uk t19 = gm_l2;
                    gm_b0_1 t20 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t18, t19);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, (((uint8_t *)t21) + 8));
    void * t23 = gm_l0;
    void * t24 = GM_LD(void *, ((uint8_t *)t23));
    void * t25 = gm_l1;
    uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)t25));
    gm_b16_8 t27 = gm_f_effect_name_prpp0ip(t24, t26);
    gm_b0_1 t28 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t22, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t29 = gm_l0;
    void * t30 = gm_l1;
    gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 8));
    gm_b0_1 t32 = gm_f_args_881ap90_sso7d0d((void *)NULL, cx, NULL, t29, t31);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_effects_mg3vf2a(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_effects_mg3vf2a F;
    void * gm_l0; /* p */
    void * gm_l1; /* set */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    gm_tiilmfd16v3fc gm_l5; /* e */
    GM_STACK_CHECK(&F, 331u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t4f5fr60fo50r gm_l6;
    void * t7 = gm_l1;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint8_t t9 = ((t8 == ((uint64_t)0ULL)));
    if (t9) {
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, (((uint8_t *)t10) + 8));
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sbvutvpa8pe3d));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(2));
        gm_b0_1 t13 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t14 = gm_l1;
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)t14));
    gm_l2 = t15;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l3;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t19 = gm_l3;
                    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t22 = gm_l3;
                    gm_tiilmfd16v3fc t23 = GM_LD(gm_tiilmfd16v3fc, (((uint8_t *)t20) + (uintptr_t)t22 * 24));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l6 + 0), t19);
                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l6 + 8), t23);
                }
                {
                    {
                        uint64_t t24 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t24;
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)&gm_l6) + 8), 24);
                        uint64_t t25 = gm_l4;
                        uint8_t t26 = (t25 > ((uint64_t)0ULL));
                        if (t26) {
                            void * t27 = gm_l0;
                            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 8));
                            gm_b16_8 t29;
                            GM_ST(void *, (uint8_t *)&t29, (void *)(gm_s0m0qaokk51g0));
                            GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(3));
                            gm_b0_1 t30 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t28, t29);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t31 = gm_l0;
                        void * t32 = (void *)((uint8_t *)&gm_l5);
                        gm_b0_1 t33 = gm_f_effect_ref_6sjtehp((void *)NULL, cx, NULL, t31, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 183, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t34 = gm_l3;
            uint64_t t35 = (uint64_t)((uint64_t)t34 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t35;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_effects_mg3vf2a_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_effects_mg3vf2a F;
    void * gm_l0; /* p */
    void * gm_l1; /* set */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    gm_tiilmfd16v3fc gm_l5; /* e */
    GM_STACK_CHECK(&F, 331u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t4f5fr60fo50r gm_l6;
    void * t7 = gm_l1;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint8_t t9 = ((t8 == ((uint64_t)0ULL)));
    if (t9) {
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, (((uint8_t *)t10) + 8));
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sbvutvpa8pe3d));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(2));
        gm_b0_1 t13 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t14 = gm_l1;
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)t14));
    gm_l2 = t15;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l3;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t19 = gm_l3;
                    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t22 = gm_l3;
                    gm_tiilmfd16v3fc t23 = GM_LD(gm_tiilmfd16v3fc, (((uint8_t *)t20) + (uintptr_t)t22 * 24));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l6 + 0), t19);
                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l6 + 8), t23);
                }
                {
                    {
                        uint64_t t24 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t24;
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)&gm_l6) + 8), 24);
                        uint64_t t25 = gm_l4;
                        uint8_t t26 = (t25 > ((uint64_t)0ULL));
                        if (t26) {
                            void * t27 = gm_l0;
                            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 8));
                            gm_b16_8 t29;
                            GM_ST(void *, (uint8_t *)&t29, (void *)(gm_s0m0qaokk51g0));
                            GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(3));
                            gm_b0_1 t30 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t28, t29);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t31 = gm_l0;
                        void * t32 = (void *)((uint8_t *)&gm_l5);
                        gm_b0_1 t33 = gm_f_effect_ref_6sjtehp_s8bq5vr((void *)NULL, cx, NULL, t31, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 183, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t34 = gm_l3;
            uint64_t t35 = (uint64_t)((uint64_t)t34 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t35;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_effects_mg3vf2a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_effects_mg3vf2a F;
    void * gm_l0; /* p */
    void * gm_l1; /* set */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    gm_tiilmfd16v3fc gm_l5; /* e */
    GM_STACK_CHECK(&F, 331u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t4f5fr60fo50r gm_l6;
    void * t7 = gm_l1;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint8_t t9 = ((t8 == ((uint64_t)0ULL)));
    if (t9) {
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, (((uint8_t *)t10) + 8));
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sbvutvpa8pe3d));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(2));
        gm_b0_1 t13 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t14 = gm_l1;
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)t14));
    gm_l2 = t15;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l3;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t19 = gm_l3;
                    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t22 = gm_l3;
                    gm_tiilmfd16v3fc t23 = GM_LD(gm_tiilmfd16v3fc, (((uint8_t *)t20) + (uintptr_t)t22 * 24));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l6 + 0), t19);
                    GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l6 + 8), t23);
                }
                {
                    {
                        uint64_t t24 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t24;
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)&gm_l6) + 8), 24);
                        uint64_t t25 = gm_l4;
                        uint8_t t26 = (t25 > ((uint64_t)0ULL));
                        if (t26) {
                            void * t27 = gm_l0;
                            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 8));
                            gm_b16_8 t29;
                            GM_ST(void *, (uint8_t *)&t29, (void *)(gm_s0m0qaokk51g0));
                            GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(3));
                            gm_b0_1 t30 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t28, t29);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t31 = gm_l0;
                        void * t32 = (void *)((uint8_t *)&gm_l5);
                        gm_b0_1 t33 = gm_f_effect_ref_6sjtehp_sso7d0d((void *)NULL, cx, NULL, t31, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 183, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t34 = gm_l3;
            uint64_t t35 = (uint64_t)((uint64_t)t34 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t35;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_empty_set_3vntabf(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_empty_set_3vntabf F;
    void * gm_l0; /* p */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tnpifv20irnph gm_l3; /* set */
    GM_STACK_CHECK_SHALLOW(&F, 143u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    uint8_t gm_l5;
    gm_tlehlk3mrhb8h gm_l6;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t8 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
            gm_l2 = t8;
            {
                {
                    void * t9 = gm_l0;
                    void * t10 = GM_LD(void *, ((uint8_t *)t9));
                    gm_t88rcucg1b7uk t11 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l6, t10, GM_CONV(gm_csguankko4lmhd, t11));
                    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t13 = (uint8_t)(t12 == ((uint8_t)25ULL));
                    if (!t13) {
                        goto gm_lb4;
                    }
                    gm_tnpifv20irnph t14 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&gm_l6) + 8));
                    gm_l3 = t14;
                    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t16 = ((t15 == ((uint64_t)0ULL)));
                    gm_l5 = t16;
                    goto gm_lb3;
                }
gm_lb4:;
                F.ret = ((uint8_t)0);
                goto gm_fret;
                gm_l5 = ((uint8_t)0);
            }
gm_lb3:;
            uint8_t t17 = gm_l5;
            gm_l4 = t17;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l4 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t18 = gm_l4;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_is_empty_set_3vntabf_c(void * a0, gm_toa2vhe3l4hfr a1) { return gm_f_is_empty_set_3vntabf(a0, &a1); }
__attribute__((aligned(4))) gm_b0_1 gm_f_key_fr74f0n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_key_fr74f0n F;
    void * gm_l0; /* p */
    void * gm_l1; /* k */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* name */
    gm_b16_8 gm_l4; /* s */
    gm_t88rcucg1b7uk gm_l5; /* t */
    gm_b16_8 gm_l6; /* b */
    uint8_t gm_l7; /* signed */
    uint16_t gm_l8; /* bits */
    uint64_t gm_l9; /* raw */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    uint8_t gm_l13; /* c */
    gm_b16_8 gm_l14; /* text */
    GM_STACK_CHECK(&F, 1014u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tlehlk3mrhb8h gm_l15;
    gm_b16_8 gm_l16;
    gm_tf5srh4mp4b3i gm_l17;
    gm_th2lqbo77pvsc gm_l18;
    void * t27 = gm_l0;
    void * t28 = GM_LD(void *, (((uint8_t *)t27) + 8));
    gm_l2 = t28;
    void * t29 = gm_l1;
    {
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)1ULL));
            if (!t31) {
                goto gm_lb2;
            }
            gm_b16_8 t32 = GM_LD(gm_b16_8, ((((uint8_t *)t29) + 8) + 8));
            gm_l3 = t32;
            void * t33 = gm_l2;
            gm_b16_8 t34 = gm_l3;
            gm_b0_1 t35 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t33, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)2ULL));
            if (!t37) {
                goto gm_lb3;
            }
            void * t38 = gm_l2;
            gm_b16_8 t39;
            GM_ST(void *, (uint8_t *)&t39, (void *)(gm_squedv51820an));
            GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(4));
            gm_b0_1 t40 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)3ULL));
            if (!t42) {
                goto gm_lb4;
            }
            gm_b16_8 t43 = GM_LD(gm_b16_8, (((uint8_t *)t29) + 8));
            gm_l4 = t43;
            gm_b16_8 t44 = gm_l4;
            void * t45 = gm_l2;
            gm_b0_1 t46 = gm_f_write_debug_string_pns0400((void *)NULL, cx, NULL, t44, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)0ULL));
            if (!t48) {
                goto gm_lb5;
            }
            gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t29) + 8));
            gm_l5 = t49;
            gm_b16_8 t50 = GM_LD(gm_b16_8, ((((uint8_t *)t29) + 8) + 8));
            gm_l6 = t50;
            void * t51 = gm_l0;
            void * t52 = GM_LD(void *, ((uint8_t *)t51));
            gm_t88rcucg1b7uk t53 = gm_l5;
            gm_f_kind_jcnt4hm((void *)&gm_l15, t52, GM_CONV(gm_csguankko4lmhd, t53));
            {
                {
                    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t55 = (uint8_t)(t54 == ((uint8_t)0ULL));
                    if (!t55) {
                        goto gm_lb7;
                    }
                    uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 8));
                    gm_l7 = t56;
                    gm_b16_8 t57 = gm_l6;
                    uint8_t t58 = gm_l7;
                    void * t59 = gm_l2;
                    gm_b0_1 t60 = gm_f_write_int_lq1ktof((void *)NULL, cx, NULL, t57, t58, t59);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)1ULL));
                    if (!t62) {
                        goto gm_lb8;
                    }
                    gm_b16_8 t63 = gm_l6;
                    void * t64 = gm_l2;
                    gm_b0_1 t65 = gm_f_write_int_lq1ktof((void *)NULL, cx, NULL, t63, ((uint8_t)0), t64);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t67 = (uint8_t)(t66 == ((uint8_t)2ULL));
                    if (!t67) {
                        goto gm_lb9;
                    }
                    gm_b16_8 t68 = gm_l6;
                    void * t69 = gm_l2;
                    gm_b0_1 t70 = gm_f_write_int_lq1ktof((void *)NULL, cx, NULL, t68, ((uint8_t)1), t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb9:;
                {
                    uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t72 = (uint8_t)(t71 == ((uint8_t)4ULL));
                    if (!t72) {
                        goto gm_lb10;
                    }
                    void * t73 = gm_l2;
                    {
                        {
                            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t75 = (t74 > ((uint64_t)0ULL));
                            if (!t75) {
                                goto gm_lb12;
                            }
                            void * t76 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)t76) + (uintptr_t)((uint64_t)0ULL) * 1));
                            uint8_t t79 = ((t78 == ((uint8_t)1ULL)));
                            if (!t79) {
                                goto gm_lb12;
                            }
                            gm_b16_8 t80;
                            GM_ST(void *, (uint8_t *)&t80, (void *)(gm_sehko5bb96s6p));
                            GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(4));
                            gm_l16 = t80;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_b16_8 t81;
                        GM_ST(void *, (uint8_t *)&t81, (void *)(gm_sogehh8t1m7tn));
                        GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(5));
                        gm_l16 = t81;
                    }
gm_lb11:;
                    gm_b16_8 t82 = gm_l16;
                    gm_b0_1 t83 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t73, t82);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb10:;
                {
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)3ULL));
                    if (!t85) {
                        goto gm_lb13;
                    }
                    uint16_t t86 = GM_LD(uint16_t, (((uint8_t *)&gm_l15) + 8));
                    gm_l8 = t86;
                    gm_l9 = ((uint64_t)0ULL);
                    gm_b16_8 t87 = gm_l6;
                    gm_l10 = t87;
                    gm_l11 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t88 = gm_l11;
                            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint8_t t90 = (t88 < t89);
                            if (!t90) {
                                goto gm_lb14;
                            }
                            {
                                uint64_t t91 = gm_l11;
                                void * t92 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t94 = gm_l11;
                                uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)t92) + (uintptr_t)t94 * 1));
                                gm_tf5srh4mp4b3i t96;
                                GM_ST(uint8_t, (uint8_t *)&t96 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t96 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t96 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t96 + 0), t91);
                                GM_ST(uint8_t, ((uint8_t *)&t96 + 8), t95);
                                gm_l17 = t96;
                                {
                                    {
                                        uint64_t t97 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
                                        gm_l12 = t97;
                                        uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 8));
                                        gm_l13 = t98;
                                        uint64_t t99 = gm_l9;
                                        uint8_t t100 = gm_l13;
                                        uint64_t t101 = (uint64_t)t100;
                                        uint64_t t102 = gm_l12;
                                        uint64_t r103; bool o104 = __builtin_mul_overflow(t102, ((uint64_t)8ULL), &r103);
                                        if (o104) gm_trap("integer overflow in `*`", gm_srcp2qdr7uqsmui, 237, 69);
                                        uint64_t t105 = r103;
                                        uint64_t t106 = (uint64_t)t105;
                                        unsigned __int128 n107 = (unsigned __int128)t106;
                                        if (n107 >= 64) gm_trap_shift((uint64_t)n107, "u64", gm_srcp2qdr7uqsmui, 237, 55);
                                        uint64_t r108 = (uint64_t)((uint64_t)t101 << (int)n107);
                                        bool o109 = (uint64_t)(r108 >> (int)n107) != t101;
                                        if (o109) gm_trap("integer overflow in `<<`", gm_srcp2qdr7uqsmui, 237, 55);
                                        uint64_t t110 = r108;
                                        uint64_t t111 = (uint64_t)(t99 | t110);
                                        gm_l9 = t111;
                                        goto gm_lb17;
                                    }
gm_lb18:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 237, 21);
                                }
gm_lb17:;
                            }
gm_lb16:;
                            uint64_t t112 = gm_l11;
                            uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                            gm_l11 = t113;
                        }
                    }
gm_lb14:;
                    {
                        {
                            uint16_t t114 = gm_l8;
                            uint8_t t115 = ((t114 == ((uint16_t)64ULL)));
                            if (!t115) {
                                goto gm_lb20;
                            }
                            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t117 = ((t116 == ((uint64_t)8ULL)));
                            if (!t117) {
                                goto gm_lb20;
                            }
                            uint64_t t118 = gm_l9;
                            double t119;
                            memset(&t119, 0, sizeof t119); memcpy(&t119, ((uint8_t *)&t118), sizeof t119 < 8 ? sizeof t119 : 8);
                            void * t120 = gm_l2;
                            gm_b0_1 t121 = gm_f_write_float_literal_b8f27pc((void *)NULL, cx, NULL, t119, ((uint16_t)64ULL), t120);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        {
                            {
                                uint16_t t122 = gm_l8;
                                uint8_t t123 = ((t122 == ((uint16_t)32ULL)));
                                if (!t123) {
                                    goto gm_lb22;
                                }
                                uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                uint8_t t125 = ((t124 == ((uint64_t)4ULL)));
                                if (!t125) {
                                    goto gm_lb22;
                                }
                                uint64_t t126 = gm_l9;
                                uint32_t t127 = (uint32_t)t126;
                                float t128;
                                memset(&t128, 0, sizeof t128); memcpy(&t128, ((uint8_t *)&t127), sizeof t128 < 4 ? sizeof t128 : 4);
                                double t129 = (double)t128;
                                void * t130 = gm_l2;
                                gm_b0_1 t131 = gm_f_write_float_literal_b8f27pc((void *)NULL, cx, NULL, t129, ((uint16_t)32ULL), t130);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb21;
                            }
gm_lb22:;
                            void * t132 = gm_l0;
                            gm_t88rcucg1b7uk t133 = gm_l5;
                            gm_b0_1 t134 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t132, t133);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t135 = gm_l2;
                            gm_b16_8 t136;
                            GM_ST(void *, (uint8_t *)&t136, (void *)(gm_s15tjb1oda5hu));
                            GM_ST(uintptr_t, (uint8_t *)&t136 + 8, (uintptr_t)(5));
                            gm_b0_1 t137 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t135, t136);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb21:;
                    }
gm_lb19:;
                    goto gm_lb6;
                }
gm_lb13:;
                {
                    {
                        {
                            {
                                void * t138 = gm_l0;
                                void * t139 = GM_LD(void *, ((uint8_t *)t138));
                                void * t140 = (void *)(((uint8_t *)t139) + 344);
                                void * t141 = gm_l1;
                                gm_t428ue2u3hf5g t142 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)t141));
                                gm_f_get_cb417nh((void *)&gm_l18, t140, &t142);
                            }
                            uint8_t t143 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
                            if (!t143) {
                                goto gm_lb25;
                            }
                            gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                            gm_l14 = t144;
                            void * t145 = gm_l2;
                            gm_b16_8 t146 = gm_l14;
                            gm_b0_1 t147 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t145, t146);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb24;
                        }
gm_lb25:;
                        void * t148 = gm_l0;
                        gm_t88rcucg1b7uk t149 = gm_l5;
                        gm_b0_1 t150 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t148, t149);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t151 = gm_l2;
                        gm_b16_8 t152;
                        GM_ST(void *, (uint8_t *)&t152, (void *)(gm_s15tjb1oda5hu));
                        GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(5));
                        gm_b0_1 t153 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t151, t152);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb24:;
                    goto gm_lb6;
                }
gm_lb23:;
                gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 230, 13);
            }
gm_lb6:;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 225, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_key_fr74f0n_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_key_fr74f0n F;
    void * gm_l0; /* p */
    void * gm_l1; /* k */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* name */
    gm_b16_8 gm_l4; /* s */
    gm_t88rcucg1b7uk gm_l5; /* t */
    gm_b16_8 gm_l6; /* b */
    uint8_t gm_l7; /* signed */
    uint16_t gm_l8; /* bits */
    uint64_t gm_l9; /* raw */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    uint8_t gm_l13; /* c */
    gm_b16_8 gm_l14; /* text */
    GM_STACK_CHECK(&F, 1014u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tlehlk3mrhb8h gm_l15;
    gm_b16_8 gm_l16;
    gm_tf5srh4mp4b3i gm_l17;
    gm_th2lqbo77pvsc gm_l18;
    void * t27 = gm_l0;
    void * t28 = GM_LD(void *, (((uint8_t *)t27) + 8));
    gm_l2 = t28;
    void * t29 = gm_l1;
    {
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)1ULL));
            if (!t31) {
                goto gm_lb2;
            }
            gm_b16_8 t32 = GM_LD(gm_b16_8, ((((uint8_t *)t29) + 8) + 8));
            gm_l3 = t32;
            void * t33 = gm_l2;
            gm_b16_8 t34 = gm_l3;
            gm_b0_1 t35 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t33, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)2ULL));
            if (!t37) {
                goto gm_lb3;
            }
            void * t38 = gm_l2;
            gm_b16_8 t39;
            GM_ST(void *, (uint8_t *)&t39, (void *)(gm_squedv51820an));
            GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(4));
            gm_b0_1 t40 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)3ULL));
            if (!t42) {
                goto gm_lb4;
            }
            gm_b16_8 t43 = GM_LD(gm_b16_8, (((uint8_t *)t29) + 8));
            gm_l4 = t43;
            gm_b16_8 t44 = gm_l4;
            void * t45 = gm_l2;
            gm_b0_1 t46 = gm_f_write_debug_string_pns0400_s8bq5vr((void *)NULL, cx, NULL, t44, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)0ULL));
            if (!t48) {
                goto gm_lb5;
            }
            gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t29) + 8));
            gm_l5 = t49;
            gm_b16_8 t50 = GM_LD(gm_b16_8, ((((uint8_t *)t29) + 8) + 8));
            gm_l6 = t50;
            void * t51 = gm_l0;
            void * t52 = GM_LD(void *, ((uint8_t *)t51));
            gm_t88rcucg1b7uk t53 = gm_l5;
            gm_f_kind_jcnt4hm((void *)&gm_l15, t52, GM_CONV(gm_csguankko4lmhd, t53));
            {
                {
                    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t55 = (uint8_t)(t54 == ((uint8_t)0ULL));
                    if (!t55) {
                        goto gm_lb7;
                    }
                    uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 8));
                    gm_l7 = t56;
                    gm_b16_8 t57 = gm_l6;
                    uint8_t t58 = gm_l7;
                    void * t59 = gm_l2;
                    gm_b0_1 t60 = gm_f_write_int_lq1ktof_s8bq5vr((void *)NULL, cx, NULL, t57, t58, t59);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)1ULL));
                    if (!t62) {
                        goto gm_lb8;
                    }
                    gm_b16_8 t63 = gm_l6;
                    void * t64 = gm_l2;
                    gm_b0_1 t65 = gm_f_write_int_lq1ktof_s8bq5vr((void *)NULL, cx, NULL, t63, ((uint8_t)0), t64);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t67 = (uint8_t)(t66 == ((uint8_t)2ULL));
                    if (!t67) {
                        goto gm_lb9;
                    }
                    gm_b16_8 t68 = gm_l6;
                    void * t69 = gm_l2;
                    gm_b0_1 t70 = gm_f_write_int_lq1ktof_s8bq5vr((void *)NULL, cx, NULL, t68, ((uint8_t)1), t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb9:;
                {
                    uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t72 = (uint8_t)(t71 == ((uint8_t)4ULL));
                    if (!t72) {
                        goto gm_lb10;
                    }
                    void * t73 = gm_l2;
                    {
                        {
                            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t75 = (t74 > ((uint64_t)0ULL));
                            if (!t75) {
                                goto gm_lb12;
                            }
                            void * t76 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)t76) + (uintptr_t)((uint64_t)0ULL) * 1));
                            uint8_t t79 = ((t78 == ((uint8_t)1ULL)));
                            if (!t79) {
                                goto gm_lb12;
                            }
                            gm_b16_8 t80;
                            GM_ST(void *, (uint8_t *)&t80, (void *)(gm_sehko5bb96s6p));
                            GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(4));
                            gm_l16 = t80;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_b16_8 t81;
                        GM_ST(void *, (uint8_t *)&t81, (void *)(gm_sogehh8t1m7tn));
                        GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(5));
                        gm_l16 = t81;
                    }
gm_lb11:;
                    gm_b16_8 t82 = gm_l16;
                    gm_b0_1 t83 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t73, t82);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb10:;
                {
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)3ULL));
                    if (!t85) {
                        goto gm_lb13;
                    }
                    uint16_t t86 = GM_LD(uint16_t, (((uint8_t *)&gm_l15) + 8));
                    gm_l8 = t86;
                    gm_l9 = ((uint64_t)0ULL);
                    gm_b16_8 t87 = gm_l6;
                    gm_l10 = t87;
                    gm_l11 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t88 = gm_l11;
                            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint8_t t90 = (t88 < t89);
                            if (!t90) {
                                goto gm_lb14;
                            }
                            {
                                uint64_t t91 = gm_l11;
                                void * t92 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t94 = gm_l11;
                                uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)t92) + (uintptr_t)t94 * 1));
                                gm_tf5srh4mp4b3i t96;
                                GM_ST(uint8_t, (uint8_t *)&t96 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t96 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t96 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t96 + 0), t91);
                                GM_ST(uint8_t, ((uint8_t *)&t96 + 8), t95);
                                gm_l17 = t96;
                                {
                                    {
                                        uint64_t t97 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
                                        gm_l12 = t97;
                                        uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 8));
                                        gm_l13 = t98;
                                        uint64_t t99 = gm_l9;
                                        uint8_t t100 = gm_l13;
                                        uint64_t t101 = (uint64_t)t100;
                                        uint64_t t102 = gm_l12;
                                        uint64_t r103; bool o104 = __builtin_mul_overflow(t102, ((uint64_t)8ULL), &r103);
                                        if (o104) gm_trap("integer overflow in `*`", gm_srcp2qdr7uqsmui, 237, 69);
                                        uint64_t t105 = r103;
                                        uint64_t t106 = (uint64_t)t105;
                                        unsigned __int128 n107 = (unsigned __int128)t106;
                                        if (n107 >= 64) gm_trap_shift((uint64_t)n107, "u64", gm_srcp2qdr7uqsmui, 237, 55);
                                        uint64_t r108 = (uint64_t)((uint64_t)t101 << (int)n107);
                                        bool o109 = (uint64_t)(r108 >> (int)n107) != t101;
                                        if (o109) gm_trap("integer overflow in `<<`", gm_srcp2qdr7uqsmui, 237, 55);
                                        uint64_t t110 = r108;
                                        uint64_t t111 = (uint64_t)(t99 | t110);
                                        gm_l9 = t111;
                                        goto gm_lb17;
                                    }
gm_lb18:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 237, 21);
                                }
gm_lb17:;
                            }
gm_lb16:;
                            uint64_t t112 = gm_l11;
                            uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                            gm_l11 = t113;
                        }
                    }
gm_lb14:;
                    {
                        {
                            uint16_t t114 = gm_l8;
                            uint8_t t115 = ((t114 == ((uint16_t)64ULL)));
                            if (!t115) {
                                goto gm_lb20;
                            }
                            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t117 = ((t116 == ((uint64_t)8ULL)));
                            if (!t117) {
                                goto gm_lb20;
                            }
                            uint64_t t118 = gm_l9;
                            double t119;
                            memset(&t119, 0, sizeof t119); memcpy(&t119, ((uint8_t *)&t118), sizeof t119 < 8 ? sizeof t119 : 8);
                            void * t120 = gm_l2;
                            gm_b0_1 t121 = gm_f_write_float_literal_b8f27pc_s8bq5vr((void *)NULL, cx, NULL, t119, ((uint16_t)64ULL), t120);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        {
                            {
                                uint16_t t122 = gm_l8;
                                uint8_t t123 = ((t122 == ((uint16_t)32ULL)));
                                if (!t123) {
                                    goto gm_lb22;
                                }
                                uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                uint8_t t125 = ((t124 == ((uint64_t)4ULL)));
                                if (!t125) {
                                    goto gm_lb22;
                                }
                                uint64_t t126 = gm_l9;
                                uint32_t t127 = (uint32_t)t126;
                                float t128;
                                memset(&t128, 0, sizeof t128); memcpy(&t128, ((uint8_t *)&t127), sizeof t128 < 4 ? sizeof t128 : 4);
                                double t129 = (double)t128;
                                void * t130 = gm_l2;
                                gm_b0_1 t131 = gm_f_write_float_literal_b8f27pc_s8bq5vr((void *)NULL, cx, NULL, t129, ((uint16_t)32ULL), t130);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb21;
                            }
gm_lb22:;
                            void * t132 = gm_l0;
                            gm_t88rcucg1b7uk t133 = gm_l5;
                            gm_b0_1 t134 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t132, t133);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t135 = gm_l2;
                            gm_b16_8 t136;
                            GM_ST(void *, (uint8_t *)&t136, (void *)(gm_s15tjb1oda5hu));
                            GM_ST(uintptr_t, (uint8_t *)&t136 + 8, (uintptr_t)(5));
                            gm_b0_1 t137 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t135, t136);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb21:;
                    }
gm_lb19:;
                    goto gm_lb6;
                }
gm_lb13:;
                {
                    {
                        {
                            {
                                void * t138 = gm_l0;
                                void * t139 = GM_LD(void *, ((uint8_t *)t138));
                                void * t140 = (void *)(((uint8_t *)t139) + 344);
                                void * t141 = gm_l1;
                                gm_t428ue2u3hf5g t142 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)t141));
                                gm_f_get_cb417nh((void *)&gm_l18, t140, &t142);
                            }
                            uint8_t t143 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
                            if (!t143) {
                                goto gm_lb25;
                            }
                            gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                            gm_l14 = t144;
                            void * t145 = gm_l2;
                            gm_b16_8 t146 = gm_l14;
                            gm_b0_1 t147 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t145, t146);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb24;
                        }
gm_lb25:;
                        void * t148 = gm_l0;
                        gm_t88rcucg1b7uk t149 = gm_l5;
                        gm_b0_1 t150 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t148, t149);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t151 = gm_l2;
                        gm_b16_8 t152;
                        GM_ST(void *, (uint8_t *)&t152, (void *)(gm_s15tjb1oda5hu));
                        GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(5));
                        gm_b0_1 t153 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t151, t152);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb24:;
                    goto gm_lb6;
                }
gm_lb23:;
                gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 230, 13);
            }
gm_lb6:;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 225, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_key_fr74f0n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_key_fr74f0n F;
    void * gm_l0; /* p */
    void * gm_l1; /* k */
    void * gm_l2; /* out */
    gm_b16_8 gm_l3; /* name */
    gm_b16_8 gm_l4; /* s */
    gm_t88rcucg1b7uk gm_l5; /* t */
    gm_b16_8 gm_l6; /* b */
    uint8_t gm_l7; /* signed */
    uint16_t gm_l8; /* bits */
    uint64_t gm_l9; /* raw */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    uint8_t gm_l13; /* c */
    gm_b16_8 gm_l14; /* text */
    GM_STACK_CHECK(&F, 1014u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tlehlk3mrhb8h gm_l15;
    gm_b16_8 gm_l16;
    gm_tf5srh4mp4b3i gm_l17;
    gm_th2lqbo77pvsc gm_l18;
    void * t27 = gm_l0;
    void * t28 = GM_LD(void *, (((uint8_t *)t27) + 8));
    gm_l2 = t28;
    void * t29 = gm_l1;
    {
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)1ULL));
            if (!t31) {
                goto gm_lb2;
            }
            gm_b16_8 t32 = GM_LD(gm_b16_8, ((((uint8_t *)t29) + 8) + 8));
            gm_l3 = t32;
            void * t33 = gm_l2;
            gm_b16_8 t34 = gm_l3;
            gm_b0_1 t35 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t33, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)2ULL));
            if (!t37) {
                goto gm_lb3;
            }
            void * t38 = gm_l2;
            gm_b16_8 t39;
            GM_ST(void *, (uint8_t *)&t39, (void *)(gm_squedv51820an));
            GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(4));
            gm_b0_1 t40 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)3ULL));
            if (!t42) {
                goto gm_lb4;
            }
            gm_b16_8 t43 = GM_LD(gm_b16_8, (((uint8_t *)t29) + 8));
            gm_l4 = t43;
            gm_b16_8 t44 = gm_l4;
            void * t45 = gm_l2;
            gm_b0_1 t46 = gm_f_write_debug_string_pns0400_sso7d0d((void *)NULL, cx, NULL, t44, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)0ULL));
            if (!t48) {
                goto gm_lb5;
            }
            gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t29) + 8));
            gm_l5 = t49;
            gm_b16_8 t50 = GM_LD(gm_b16_8, ((((uint8_t *)t29) + 8) + 8));
            gm_l6 = t50;
            void * t51 = gm_l0;
            void * t52 = GM_LD(void *, ((uint8_t *)t51));
            gm_t88rcucg1b7uk t53 = gm_l5;
            gm_f_kind_jcnt4hm((void *)&gm_l15, t52, GM_CONV(gm_csguankko4lmhd, t53));
            {
                {
                    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t55 = (uint8_t)(t54 == ((uint8_t)0ULL));
                    if (!t55) {
                        goto gm_lb7;
                    }
                    uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 8));
                    gm_l7 = t56;
                    gm_b16_8 t57 = gm_l6;
                    uint8_t t58 = gm_l7;
                    void * t59 = gm_l2;
                    gm_b0_1 t60 = gm_f_write_int_lq1ktof_sso7d0d((void *)NULL, cx, NULL, t57, t58, t59);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)1ULL));
                    if (!t62) {
                        goto gm_lb8;
                    }
                    gm_b16_8 t63 = gm_l6;
                    void * t64 = gm_l2;
                    gm_b0_1 t65 = gm_f_write_int_lq1ktof_sso7d0d((void *)NULL, cx, NULL, t63, ((uint8_t)0), t64);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t67 = (uint8_t)(t66 == ((uint8_t)2ULL));
                    if (!t67) {
                        goto gm_lb9;
                    }
                    gm_b16_8 t68 = gm_l6;
                    void * t69 = gm_l2;
                    gm_b0_1 t70 = gm_f_write_int_lq1ktof_sso7d0d((void *)NULL, cx, NULL, t68, ((uint8_t)1), t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb9:;
                {
                    uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t72 = (uint8_t)(t71 == ((uint8_t)4ULL));
                    if (!t72) {
                        goto gm_lb10;
                    }
                    void * t73 = gm_l2;
                    {
                        {
                            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t75 = (t74 > ((uint64_t)0ULL));
                            if (!t75) {
                                goto gm_lb12;
                            }
                            void * t76 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)t76) + (uintptr_t)((uint64_t)0ULL) * 1));
                            uint8_t t79 = ((t78 == ((uint8_t)1ULL)));
                            if (!t79) {
                                goto gm_lb12;
                            }
                            gm_b16_8 t80;
                            GM_ST(void *, (uint8_t *)&t80, (void *)(gm_sehko5bb96s6p));
                            GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(4));
                            gm_l16 = t80;
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_b16_8 t81;
                        GM_ST(void *, (uint8_t *)&t81, (void *)(gm_sogehh8t1m7tn));
                        GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(5));
                        gm_l16 = t81;
                    }
gm_lb11:;
                    gm_b16_8 t82 = gm_l16;
                    gm_b0_1 t83 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t73, t82);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb6;
                }
gm_lb10:;
                {
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)3ULL));
                    if (!t85) {
                        goto gm_lb13;
                    }
                    uint16_t t86 = GM_LD(uint16_t, (((uint8_t *)&gm_l15) + 8));
                    gm_l8 = t86;
                    gm_l9 = ((uint64_t)0ULL);
                    gm_b16_8 t87 = gm_l6;
                    gm_l10 = t87;
                    gm_l11 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t88 = gm_l11;
                            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint8_t t90 = (t88 < t89);
                            if (!t90) {
                                goto gm_lb14;
                            }
                            {
                                uint64_t t91 = gm_l11;
                                void * t92 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t94 = gm_l11;
                                uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)t92) + (uintptr_t)t94 * 1));
                                gm_tf5srh4mp4b3i t96;
                                GM_ST(uint8_t, (uint8_t *)&t96 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t96 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t96 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t96 + 0), t91);
                                GM_ST(uint8_t, ((uint8_t *)&t96 + 8), t95);
                                gm_l17 = t96;
                                {
                                    {
                                        uint64_t t97 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
                                        gm_l12 = t97;
                                        uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 8));
                                        gm_l13 = t98;
                                        uint64_t t99 = gm_l9;
                                        uint8_t t100 = gm_l13;
                                        uint64_t t101 = (uint64_t)t100;
                                        uint64_t t102 = gm_l12;
                                        uint64_t r103; bool o104 = __builtin_mul_overflow(t102, ((uint64_t)8ULL), &r103);
                                        if (o104) gm_trap("integer overflow in `*`", gm_srcp2qdr7uqsmui, 237, 69);
                                        uint64_t t105 = r103;
                                        uint64_t t106 = (uint64_t)t105;
                                        unsigned __int128 n107 = (unsigned __int128)t106;
                                        if (n107 >= 64) gm_trap_shift((uint64_t)n107, "u64", gm_srcp2qdr7uqsmui, 237, 55);
                                        uint64_t r108 = (uint64_t)((uint64_t)t101 << (int)n107);
                                        bool o109 = (uint64_t)(r108 >> (int)n107) != t101;
                                        if (o109) gm_trap("integer overflow in `<<`", gm_srcp2qdr7uqsmui, 237, 55);
                                        uint64_t t110 = r108;
                                        uint64_t t111 = (uint64_t)(t99 | t110);
                                        gm_l9 = t111;
                                        goto gm_lb17;
                                    }
gm_lb18:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 237, 21);
                                }
gm_lb17:;
                            }
gm_lb16:;
                            uint64_t t112 = gm_l11;
                            uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                            gm_l11 = t113;
                        }
                    }
gm_lb14:;
                    {
                        {
                            uint16_t t114 = gm_l8;
                            uint8_t t115 = ((t114 == ((uint16_t)64ULL)));
                            if (!t115) {
                                goto gm_lb20;
                            }
                            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t117 = ((t116 == ((uint64_t)8ULL)));
                            if (!t117) {
                                goto gm_lb20;
                            }
                            uint64_t t118 = gm_l9;
                            double t119;
                            memset(&t119, 0, sizeof t119); memcpy(&t119, ((uint8_t *)&t118), sizeof t119 < 8 ? sizeof t119 : 8);
                            void * t120 = gm_l2;
                            gm_b0_1 t121 = gm_f_write_float_literal_b8f27pc_sso7d0d((void *)NULL, cx, NULL, t119, ((uint16_t)64ULL), t120);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        {
                            {
                                uint16_t t122 = gm_l8;
                                uint8_t t123 = ((t122 == ((uint16_t)32ULL)));
                                if (!t123) {
                                    goto gm_lb22;
                                }
                                uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                uint8_t t125 = ((t124 == ((uint64_t)4ULL)));
                                if (!t125) {
                                    goto gm_lb22;
                                }
                                uint64_t t126 = gm_l9;
                                uint32_t t127 = (uint32_t)t126;
                                float t128;
                                memset(&t128, 0, sizeof t128); memcpy(&t128, ((uint8_t *)&t127), sizeof t128 < 4 ? sizeof t128 : 4);
                                double t129 = (double)t128;
                                void * t130 = gm_l2;
                                gm_b0_1 t131 = gm_f_write_float_literal_b8f27pc_sso7d0d((void *)NULL, cx, NULL, t129, ((uint16_t)32ULL), t130);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb21;
                            }
gm_lb22:;
                            void * t132 = gm_l0;
                            gm_t88rcucg1b7uk t133 = gm_l5;
                            gm_b0_1 t134 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t132, t133);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t135 = gm_l2;
                            gm_b16_8 t136;
                            GM_ST(void *, (uint8_t *)&t136, (void *)(gm_s15tjb1oda5hu));
                            GM_ST(uintptr_t, (uint8_t *)&t136 + 8, (uintptr_t)(5));
                            gm_b0_1 t137 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t135, t136);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb21:;
                    }
gm_lb19:;
                    goto gm_lb6;
                }
gm_lb13:;
                {
                    {
                        {
                            {
                                void * t138 = gm_l0;
                                void * t139 = GM_LD(void *, ((uint8_t *)t138));
                                void * t140 = (void *)(((uint8_t *)t139) + 344);
                                void * t141 = gm_l1;
                                gm_t428ue2u3hf5g t142 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)t141));
                                gm_f_get_cb417nh((void *)&gm_l18, t140, &t142);
                            }
                            uint8_t t143 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
                            if (!t143) {
                                goto gm_lb25;
                            }
                            gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                            gm_l14 = t144;
                            void * t145 = gm_l2;
                            gm_b16_8 t146 = gm_l14;
                            gm_b0_1 t147 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t145, t146);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb24;
                        }
gm_lb25:;
                        void * t148 = gm_l0;
                        gm_t88rcucg1b7uk t149 = gm_l5;
                        gm_b0_1 t150 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t148, t149);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t151 = gm_l2;
                        gm_b16_8 t152;
                        GM_ST(void *, (uint8_t *)&t152, (void *)(gm_s15tjb1oda5hu));
                        GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(5));
                        gm_b0_1 t153 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t151, t152);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb24:;
                    goto gm_lb6;
                }
gm_lb23:;
                gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 230, 13);
            }
gm_lb6:;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 225, 5);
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
inline __attribute__((aligned(4))) int64_t gm_f_parse_exponent_4uekfcv(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_parse_exponent_4uekfcv F;
    gm_b16_8 gm_l0; /* t */
    uint8_t gm_l1; /* negative */
    int64_t gm_l2; /* v */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint8_t gm_l5; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 248u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l6;
    int64_t gm_l7;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t10 = (t9 > ((uint64_t)0ULL));
    if (t10) {
        void * t11 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)t11) + (uintptr_t)((uint64_t)0ULL) * 1));
        uint8_t t14 = ((t13 == ((uint8_t)45ULL)));
        gm_l6 = t14;
    } else {
        gm_l6 = ((uint8_t)0);
    }
    uint8_t t15 = gm_l6;
    gm_l1 = t15;
    gm_l2 = ((int64_t)0LL);
    gm_b16_8 t16 = gm_l0;
    gm_l3 = t16;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t17 = gm_l4;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t22 = gm_l4;
                {
                    {
                        uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)t22 * 1));
                        gm_l5 = t23;
                        {
                            {
                                uint8_t t24 = gm_l5;
                                uint8_t t25 = (t24 >= ((uint8_t)48ULL));
                                if (!t25) {
                                    goto gm_lb7;
                                }
                                uint8_t t26 = gm_l5;
                                uint8_t t27 = (t26 <= ((uint8_t)57ULL));
                                if (!t27) {
                                    goto gm_lb7;
                                }
                                int64_t t28 = gm_l2;
                                int64_t r29; bool o30 = __builtin_mul_overflow(t28, ((int64_t)10LL), &r29);
                                if (o30) gm_trap("integer overflow in `*`", gm_srcp2qdr7uqsmui, 318, 40);
                                int64_t t31 = r29;
                                uint8_t t32 = gm_l5;
                                uint8_t x35 = t32;
                                uint8_t r33 = (uint8_t)(x35 - ((uint8_t)48ULL)); bool o34 = r33 > x35;
                                if (o34) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 318, 53);
                                uint8_t t36 = r33;
                                int64_t t37 = (int64_t)t36;
                                int64_t r38; bool o39 = __builtin_add_overflow(t31, t37, &r38);
                                if (o39) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 318, 40);
                                int64_t t40 = r38;
                                gm_l2 = t40;
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 317, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t41 = gm_l4;
            uint64_t t42 = (uint64_t)((uint64_t)t41 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t42;
        }
    }
gm_lb1:;
    uint8_t t43 = gm_l1;
    if (t43) {
        int64_t t44 = gm_l2;
        if (t44 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 320, 20);
        int64_t t45 = (int64_t)((uint64_t)0 - (uint64_t)t44);
        gm_l7 = t45;
    } else {
        int64_t t46 = gm_l2;
        gm_l7 = t46;
    }
    int64_t t47 = gm_l7;
    F.ret = t47;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) gm_cs32e03j420uj1 gm_f_printer_h7jigd7_c(void * a0, void * a1) { gm_tmm67r2c94d5j gm_r; gm_f_printer_h7jigd7(&gm_r, a0, a1); return GM_CONV(gm_cs32e03j420uj1, gm_r); }
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_effects_vieja9u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_effects_vieja9u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_uguln8a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_sig_uguln8a F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* head */
    void * gm_l2; /* sig */
    void * gm_l3; /* out */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    gm_t88rcucg1b7uk gm_l7; /* t */
    GM_STACK_CHECK(&F, 494u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlcm4lvu3g1a8 gm_l8;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 8));
    gm_l3 = t8;
    void * t9 = gm_l2;
    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t9) + 40));
    if (t10) {
        void * t11 = gm_l3;
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sb7t8ia5pj1l5));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(18));
        gm_b0_1 t13 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t14 = gm_l3;
    gm_b16_8 t15 = gm_l1;
    gm_tnpifv20irnph t16;
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t15);
    gm_b0_1 t17 = gm_f_write_e9824eu((void *)NULL, cx, NULL, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t18 = gm_l2;
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)t18));
    gm_l4 = t19;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l5;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                uint64_t t23 = gm_l5;
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t26 = gm_l5;
                gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
                gm_tlcm4lvu3g1a8 t28;
                GM_ST(uint32_t, (uint8_t *)&t28 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t28 + 0), t23);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t28 + 8), t27);
                gm_l8 = t28;
                {
                    {
                        uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
                        gm_l6 = t29;
                        gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l8) + 8));
                        gm_l7 = t30;
                        uint64_t t31 = gm_l6;
                        uint8_t t32 = (t31 > ((uint64_t)0ULL));
                        if (t32) {
                            void * t33 = gm_l3;
                            gm_b16_8 t34;
                            GM_ST(void *, (uint8_t *)&t34, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(2));
                            gm_b0_1 t35 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t33, t34);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t36 = gm_l0;
                        gm_t88rcucg1b7uk t37 = gm_l7;
                        gm_b0_1 t38 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t36, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 162, 5);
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
    void * t41 = gm_l3;
    gm_b0_1 t42 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t41, ((uint8_t)41ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t43 = gm_l0;
    void * t44 = GM_LD(void *, ((uint8_t *)t43));
    void * t45 = gm_l2;
    gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t45) + 16));
    uint8_t t47 = gm_f_is_unit_n83ttnb(t44, GM_CONV(gm_csguankko4lmhd, t46));
    uint8_t t48 = (uint8_t)!t47;
    if (t48) {
        void * t49 = gm_l3;
        gm_b16_8 t50;
        GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sdbvaa960ee0f));
        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(4));
        gm_b0_1 t51 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t49, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t52 = gm_l0;
        void * t53 = gm_l2;
        gm_t88rcucg1b7uk t54 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t53) + 16));
        gm_b0_1 t55 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t52, t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t56 = gm_l2;
    uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t56) + 24) + 8));
    uint8_t t58 = (t57 > ((uint64_t)0ULL));
    if (t58) {
        void * t59 = gm_l3;
        gm_b16_8 t60;
        GM_ST(void *, (uint8_t *)&t60, (void *)(gm_s5j8t1cg2erp9));
        GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(7));
        gm_b0_1 t61 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t62 = gm_l0;
        void * t63 = gm_l2;
        void * t64 = (void *)(((uint8_t *)t63) + 24);
        gm_b0_1 t65 = gm_f_effects_mg3vf2a((void *)NULL, cx, NULL, t62, t64);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_uguln8a_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_sig_uguln8a F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* head */
    void * gm_l2; /* sig */
    void * gm_l3; /* out */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    gm_t88rcucg1b7uk gm_l7; /* t */
    GM_STACK_CHECK(&F, 494u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlcm4lvu3g1a8 gm_l8;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 8));
    gm_l3 = t8;
    void * t9 = gm_l2;
    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t9) + 40));
    if (t10) {
        void * t11 = gm_l3;
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sb7t8ia5pj1l5));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(18));
        gm_b0_1 t13 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t14 = gm_l3;
    gm_b16_8 t15 = gm_l1;
    gm_tnpifv20irnph t16;
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t15);
    gm_b0_1 t17 = gm_f_write_e9824eu_s8bq5vr((void *)NULL, cx, NULL, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t18 = gm_l2;
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)t18));
    gm_l4 = t19;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l5;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                uint64_t t23 = gm_l5;
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t26 = gm_l5;
                gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
                gm_tlcm4lvu3g1a8 t28;
                GM_ST(uint32_t, (uint8_t *)&t28 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t28 + 0), t23);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t28 + 8), t27);
                gm_l8 = t28;
                {
                    {
                        uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
                        gm_l6 = t29;
                        gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l8) + 8));
                        gm_l7 = t30;
                        uint64_t t31 = gm_l6;
                        uint8_t t32 = (t31 > ((uint64_t)0ULL));
                        if (t32) {
                            void * t33 = gm_l3;
                            gm_b16_8 t34;
                            GM_ST(void *, (uint8_t *)&t34, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(2));
                            gm_b0_1 t35 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t33, t34);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t36 = gm_l0;
                        gm_t88rcucg1b7uk t37 = gm_l7;
                        gm_b0_1 t38 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t36, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 162, 5);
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
    void * t41 = gm_l3;
    gm_b0_1 t42 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t41, ((uint8_t)41ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t43 = gm_l0;
    void * t44 = GM_LD(void *, ((uint8_t *)t43));
    void * t45 = gm_l2;
    gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t45) + 16));
    uint8_t t47 = gm_f_is_unit_n83ttnb(t44, GM_CONV(gm_csguankko4lmhd, t46));
    uint8_t t48 = (uint8_t)!t47;
    if (t48) {
        void * t49 = gm_l3;
        gm_b16_8 t50;
        GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sdbvaa960ee0f));
        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(4));
        gm_b0_1 t51 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t49, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t52 = gm_l0;
        void * t53 = gm_l2;
        gm_t88rcucg1b7uk t54 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t53) + 16));
        gm_b0_1 t55 = gm_f_ty_vka2r8h_s8bq5vr((void *)NULL, cx, NULL, t52, t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t56 = gm_l2;
    uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t56) + 24) + 8));
    uint8_t t58 = (t57 > ((uint64_t)0ULL));
    if (t58) {
        void * t59 = gm_l3;
        gm_b16_8 t60;
        GM_ST(void *, (uint8_t *)&t60, (void *)(gm_s5j8t1cg2erp9));
        GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(7));
        gm_b0_1 t61 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t62 = gm_l0;
        void * t63 = gm_l2;
        void * t64 = (void *)(((uint8_t *)t63) + 24);
        gm_b0_1 t65 = gm_f_effects_mg3vf2a_s8bq5vr((void *)NULL, cx, NULL, t62, t64);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_uguln8a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_sig_uguln8a F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* head */
    void * gm_l2; /* sig */
    void * gm_l3; /* out */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    gm_t88rcucg1b7uk gm_l7; /* t */
    GM_STACK_CHECK(&F, 494u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlcm4lvu3g1a8 gm_l8;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 8));
    gm_l3 = t8;
    void * t9 = gm_l2;
    uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t9) + 40));
    if (t10) {
        void * t11 = gm_l3;
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sb7t8ia5pj1l5));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(18));
        gm_b0_1 t13 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t14 = gm_l3;
    gm_b16_8 t15 = gm_l1;
    gm_tnpifv20irnph t16;
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t15);
    gm_b0_1 t17 = gm_f_write_e9824eu_sso7d0d((void *)NULL, cx, NULL, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t18 = gm_l2;
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)t18));
    gm_l4 = t19;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l5;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                uint64_t t23 = gm_l5;
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t26 = gm_l5;
                gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
                gm_tlcm4lvu3g1a8 t28;
                GM_ST(uint32_t, (uint8_t *)&t28 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t28 + 0), t23);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t28 + 8), t27);
                gm_l8 = t28;
                {
                    {
                        uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
                        gm_l6 = t29;
                        gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l8) + 8));
                        gm_l7 = t30;
                        uint64_t t31 = gm_l6;
                        uint8_t t32 = (t31 > ((uint64_t)0ULL));
                        if (t32) {
                            void * t33 = gm_l3;
                            gm_b16_8 t34;
                            GM_ST(void *, (uint8_t *)&t34, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(2));
                            gm_b0_1 t35 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t33, t34);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t36 = gm_l0;
                        gm_t88rcucg1b7uk t37 = gm_l7;
                        gm_b0_1 t38 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t36, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 162, 5);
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
    void * t41 = gm_l3;
    gm_b0_1 t42 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t41, ((uint8_t)41ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t43 = gm_l0;
    void * t44 = GM_LD(void *, ((uint8_t *)t43));
    void * t45 = gm_l2;
    gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t45) + 16));
    uint8_t t47 = gm_f_is_unit_n83ttnb(t44, GM_CONV(gm_csguankko4lmhd, t46));
    uint8_t t48 = (uint8_t)!t47;
    if (t48) {
        void * t49 = gm_l3;
        gm_b16_8 t50;
        GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sdbvaa960ee0f));
        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(4));
        gm_b0_1 t51 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t49, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t52 = gm_l0;
        void * t53 = gm_l2;
        gm_t88rcucg1b7uk t54 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t53) + 16));
        gm_b0_1 t55 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t52, t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t56 = gm_l2;
    uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t56) + 24) + 8));
    uint8_t t58 = (t57 > ((uint64_t)0ULL));
    if (t58) {
        void * t59 = gm_l3;
        gm_b16_8 t60;
        GM_ST(void *, (uint8_t *)&t60, (void *)(gm_s5j8t1cg2erp9));
        GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(7));
        gm_b0_1 t61 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t62 = gm_l0;
        void * t63 = gm_l2;
        void * t64 = (void *)(((uint8_t *)t63) + 24);
        gm_b0_1 t65 = gm_f_effects_mg3vf2a_sso7d0d((void *)NULL, cx, NULL, t62, t64);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_ty_vka2r8h F;
    void * gm_l0; /* p */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    uint32_t gm_l2; /* left */
    GM_STACK_CHECK(&F, 154u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)t2) + 16));
    uint8_t t4 = ((t3 == ((uint32_t)0ULL)));
    if (t4) {
        gm_l2 = ((uint32_t)300ULL);
    } else {
        void * t5 = gm_l0;
        uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t5) + 20));
        gm_l2 = t6;
    }
    uint32_t t7 = gm_l2;
    uint8_t t8 = ((t7 == ((uint32_t)0ULL)));
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 8));
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_soqt3jnmovq5l));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(3));
        gm_b0_1 t12 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t14) + 16));
    uint32_t r16; bool o17 = __builtin_add_overflow(t15, ((uint32_t)1ULL), &r16);
    if (o17) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 47, 5);
    uint32_t t18 = r16;
    GM_ST(uint32_t, (((uint8_t *)t13) + 16), t18);
    void * t19 = gm_l0;
    uint32_t t20 = gm_l2;
    uint32_t x23 = t20;
    uint32_t r21 = (uint32_t)(x23 - ((uint32_t)1ULL)); bool o22 = r21 > x23;
    if (o22) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 48, 14);
    uint32_t t24 = r21;
    GM_ST(uint32_t, (((uint8_t *)t19) + 20), t24);
    void * t25 = gm_l0;
    gm_t88rcucg1b7uk t26 = gm_l1;
    gm_b0_1 t27 = gm_f_components_dvsj2j9((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t28 = gm_l0;
    void * t29 = gm_l0;
    uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)t29) + 16));
    uint32_t x33 = t30;
    uint32_t r31 = (uint32_t)(x33 - ((uint32_t)1ULL)); bool o32 = r31 > x33;
    if (o32) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 50, 5);
    uint32_t t34 = r31;
    GM_ST(uint32_t, (((uint8_t *)t28) + 16), t34);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_ty_vka2r8h F;
    void * gm_l0; /* p */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    uint32_t gm_l2; /* left */
    GM_STACK_CHECK(&F, 154u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)t2) + 16));
    uint8_t t4 = ((t3 == ((uint32_t)0ULL)));
    if (t4) {
        gm_l2 = ((uint32_t)300ULL);
    } else {
        void * t5 = gm_l0;
        uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t5) + 20));
        gm_l2 = t6;
    }
    uint32_t t7 = gm_l2;
    uint8_t t8 = ((t7 == ((uint32_t)0ULL)));
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 8));
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_soqt3jnmovq5l));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(3));
        gm_b0_1 t12 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t14) + 16));
    uint32_t r16; bool o17 = __builtin_add_overflow(t15, ((uint32_t)1ULL), &r16);
    if (o17) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 47, 5);
    uint32_t t18 = r16;
    GM_ST(uint32_t, (((uint8_t *)t13) + 16), t18);
    void * t19 = gm_l0;
    uint32_t t20 = gm_l2;
    uint32_t x23 = t20;
    uint32_t r21 = (uint32_t)(x23 - ((uint32_t)1ULL)); bool o22 = r21 > x23;
    if (o22) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 48, 14);
    uint32_t t24 = r21;
    GM_ST(uint32_t, (((uint8_t *)t19) + 20), t24);
    void * t25 = gm_l0;
    gm_t88rcucg1b7uk t26 = gm_l1;
    gm_b0_1 t27 = gm_f_components_dvsj2j9_s8bq5vr((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t28 = gm_l0;
    void * t29 = gm_l0;
    uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)t29) + 16));
    uint32_t x33 = t30;
    uint32_t r31 = (uint32_t)(x33 - ((uint32_t)1ULL)); bool o32 = r31 > x33;
    if (o32) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 50, 5);
    uint32_t t34 = r31;
    GM_ST(uint32_t, (((uint8_t *)t28) + 16), t34);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_ty_vka2r8h F;
    void * gm_l0; /* p */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    uint32_t gm_l2; /* left */
    GM_STACK_CHECK(&F, 154u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)t2) + 16));
    uint8_t t4 = ((t3 == ((uint32_t)0ULL)));
    if (t4) {
        gm_l2 = ((uint32_t)300ULL);
    } else {
        void * t5 = gm_l0;
        uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t5) + 20));
        gm_l2 = t6;
    }
    uint32_t t7 = gm_l2;
    uint8_t t8 = ((t7 == ((uint32_t)0ULL)));
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 8));
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_soqt3jnmovq5l));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(3));
        gm_b0_1 t12 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t14) + 16));
    uint32_t r16; bool o17 = __builtin_add_overflow(t15, ((uint32_t)1ULL), &r16);
    if (o17) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 47, 5);
    uint32_t t18 = r16;
    GM_ST(uint32_t, (((uint8_t *)t13) + 16), t18);
    void * t19 = gm_l0;
    uint32_t t20 = gm_l2;
    uint32_t x23 = t20;
    uint32_t r21 = (uint32_t)(x23 - ((uint32_t)1ULL)); bool o22 = r21 > x23;
    if (o22) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 48, 14);
    uint32_t t24 = r21;
    GM_ST(uint32_t, (((uint8_t *)t19) + 20), t24);
    void * t25 = gm_l0;
    gm_t88rcucg1b7uk t26 = gm_l1;
    gm_b0_1 t27 = gm_f_components_dvsj2j9_sso7d0d((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t28 = gm_l0;
    void * t29 = gm_l0;
    uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)t29) + 16));
    uint32_t x33 = t30;
    uint32_t r31 = (uint32_t)(x33 - ((uint32_t)1ULL)); bool o32 = r31 > x33;
    if (o32) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 50, 5);
    uint32_t t34 = r31;
    GM_ST(uint32_t, (((uint8_t *)t28) + 16), t34);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_write_debug_string_pns0400(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_write_debug_string_pns0400 F;
    gm_b16_8 gm_l0; /* s */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 320u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    void * t15 = gm_l1;
    gm_b0_1 t16 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t15, ((uint8_t)34ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t17 = gm_l0;
    gm_l2 = t17;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l3;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t23 = gm_l3;
                {
                    {
                        uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)t23 * 1));
                        gm_l4 = t24;
                        {
                            {
                                uint8_t t25 = gm_l4;
                                uint8_t t26 = ((t25 == ((uint8_t)34ULL)));
                                if (!t26) {
                                    goto gm_lb7;
                                }
                                void * t27 = gm_l1;
                                gm_b16_8 t28;
                                GM_ST(void *, (uint8_t *)&t28, (void *)(gm_smee1janbl2t9));
                                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(2));
                                gm_b0_1 t29 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t27, t28);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t30 = gm_l4;
                                uint8_t t31 = ((t30 == ((uint8_t)92ULL)));
                                if (!t31) {
                                    goto gm_lb8;
                                }
                                void * t32 = gm_l1;
                                gm_b16_8 t33;
                                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s3p8gug7bvl1p));
                                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(2));
                                gm_b0_1 t34 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t32, t33);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t35 = gm_l4;
                                uint8_t t36 = ((t35 == ((uint8_t)10ULL)));
                                if (!t36) {
                                    goto gm_lb9;
                                }
                                void * t37 = gm_l1;
                                gm_b16_8 t38;
                                GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s6gt8b7hsisgu));
                                GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(2));
                                gm_b0_1 t39 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t37, t38);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            {
                                uint8_t t40 = gm_l4;
                                uint8_t t41 = ((t40 == ((uint8_t)13ULL)));
                                if (!t41) {
                                    goto gm_lb10;
                                }
                                void * t42 = gm_l1;
                                gm_b16_8 t43;
                                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s9cb6j5ok7bdk));
                                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(2));
                                gm_b0_1 t44 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t42, t43);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                uint8_t t45 = gm_l4;
                                uint8_t t46 = ((t45 == ((uint8_t)9ULL)));
                                if (!t46) {
                                    goto gm_lb11;
                                }
                                void * t47 = gm_l1;
                                gm_b16_8 t48;
                                GM_ST(void *, (uint8_t *)&t48, (void *)(gm_s22g482qk7a40));
                                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(2));
                                gm_b0_1 t49 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t47, t48);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t50 = gm_l4;
                                uint8_t t51 = ((t50 == ((uint8_t)0ULL)));
                                if (!t51) {
                                    goto gm_lb12;
                                }
                                void * t52 = gm_l1;
                                gm_b16_8 t53;
                                GM_ST(void *, (uint8_t *)&t53, (void *)(gm_s2v5amvfkfoll));
                                GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(2));
                                gm_b0_1 t54 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t52, t53);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb12:;
                            {
                                uint8_t t55 = gm_l4;
                                uint8_t t56 = (t55 < ((uint8_t)32ULL));
                                if (t56) {
                                    gm_l5 = ((uint8_t)1);
                                } else {
                                    uint8_t t57 = gm_l4;
                                    uint8_t t58 = ((t57 == ((uint8_t)127ULL)));
                                    gm_l5 = t58;
                                }
                                uint8_t t59 = gm_l5;
                                if (t59) {
                                    void * t60 = gm_l1;
                                    uint8_t t61 = gm_l4;
                                    gm_t9qkh0rsooc8d t62;
                                    GM_ST(uint8_t, ((uint8_t *)&t62 + 0), t61);
                                    gm_b0_1 t63 = gm_f_write_kki8q0t((void *)NULL, cx, NULL, t60, t62);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                } else {
                                    void * t64 = gm_l1;
                                    uint8_t t65 = gm_l4;
                                    gm_b0_1 t66 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t64, t65);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 354, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 353, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t67 = gm_l3;
            uint64_t t68 = (uint64_t)((uint64_t)t67 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t68;
        }
    }
gm_lb1:;
    void * t69 = gm_l1;
    gm_b0_1 t70 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t69, ((uint8_t)34ULL));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_debug_string_pns0400_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_write_debug_string_pns0400 F;
    gm_b16_8 gm_l0; /* s */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 320u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    void * t15 = gm_l1;
    gm_b0_1 t16 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t15, ((uint8_t)34ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t17 = gm_l0;
    gm_l2 = t17;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l3;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t23 = gm_l3;
                {
                    {
                        uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)t23 * 1));
                        gm_l4 = t24;
                        {
                            {
                                uint8_t t25 = gm_l4;
                                uint8_t t26 = ((t25 == ((uint8_t)34ULL)));
                                if (!t26) {
                                    goto gm_lb7;
                                }
                                void * t27 = gm_l1;
                                gm_b16_8 t28;
                                GM_ST(void *, (uint8_t *)&t28, (void *)(gm_smee1janbl2t9));
                                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(2));
                                gm_b0_1 t29 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t27, t28);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t30 = gm_l4;
                                uint8_t t31 = ((t30 == ((uint8_t)92ULL)));
                                if (!t31) {
                                    goto gm_lb8;
                                }
                                void * t32 = gm_l1;
                                gm_b16_8 t33;
                                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s3p8gug7bvl1p));
                                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(2));
                                gm_b0_1 t34 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t32, t33);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t35 = gm_l4;
                                uint8_t t36 = ((t35 == ((uint8_t)10ULL)));
                                if (!t36) {
                                    goto gm_lb9;
                                }
                                void * t37 = gm_l1;
                                gm_b16_8 t38;
                                GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s6gt8b7hsisgu));
                                GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(2));
                                gm_b0_1 t39 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t37, t38);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            {
                                uint8_t t40 = gm_l4;
                                uint8_t t41 = ((t40 == ((uint8_t)13ULL)));
                                if (!t41) {
                                    goto gm_lb10;
                                }
                                void * t42 = gm_l1;
                                gm_b16_8 t43;
                                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s9cb6j5ok7bdk));
                                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(2));
                                gm_b0_1 t44 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t42, t43);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                uint8_t t45 = gm_l4;
                                uint8_t t46 = ((t45 == ((uint8_t)9ULL)));
                                if (!t46) {
                                    goto gm_lb11;
                                }
                                void * t47 = gm_l1;
                                gm_b16_8 t48;
                                GM_ST(void *, (uint8_t *)&t48, (void *)(gm_s22g482qk7a40));
                                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(2));
                                gm_b0_1 t49 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t47, t48);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t50 = gm_l4;
                                uint8_t t51 = ((t50 == ((uint8_t)0ULL)));
                                if (!t51) {
                                    goto gm_lb12;
                                }
                                void * t52 = gm_l1;
                                gm_b16_8 t53;
                                GM_ST(void *, (uint8_t *)&t53, (void *)(gm_s2v5amvfkfoll));
                                GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(2));
                                gm_b0_1 t54 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t52, t53);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb12:;
                            {
                                uint8_t t55 = gm_l4;
                                uint8_t t56 = (t55 < ((uint8_t)32ULL));
                                if (t56) {
                                    gm_l5 = ((uint8_t)1);
                                } else {
                                    uint8_t t57 = gm_l4;
                                    uint8_t t58 = ((t57 == ((uint8_t)127ULL)));
                                    gm_l5 = t58;
                                }
                                uint8_t t59 = gm_l5;
                                if (t59) {
                                    void * t60 = gm_l1;
                                    uint8_t t61 = gm_l4;
                                    gm_t9qkh0rsooc8d t62;
                                    GM_ST(uint8_t, ((uint8_t *)&t62 + 0), t61);
                                    gm_b0_1 t63 = gm_f_write_kki8q0t_s8bq5vr((void *)NULL, cx, NULL, t60, t62);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                } else {
                                    void * t64 = gm_l1;
                                    uint8_t t65 = gm_l4;
                                    gm_b0_1 t66 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t64, t65);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 354, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 353, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t67 = gm_l3;
            uint64_t t68 = (uint64_t)((uint64_t)t67 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t68;
        }
    }
gm_lb1:;
    void * t69 = gm_l1;
    gm_b0_1 t70 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t69, ((uint8_t)34ULL));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_debug_string_pns0400_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_write_debug_string_pns0400 F;
    gm_b16_8 gm_l0; /* s */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 320u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    void * t15 = gm_l1;
    gm_b0_1 t16 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t15, ((uint8_t)34ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t17 = gm_l0;
    gm_l2 = t17;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l3;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t23 = gm_l3;
                {
                    {
                        uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)t23 * 1));
                        gm_l4 = t24;
                        {
                            {
                                uint8_t t25 = gm_l4;
                                uint8_t t26 = ((t25 == ((uint8_t)34ULL)));
                                if (!t26) {
                                    goto gm_lb7;
                                }
                                void * t27 = gm_l1;
                                gm_b16_8 t28;
                                GM_ST(void *, (uint8_t *)&t28, (void *)(gm_smee1janbl2t9));
                                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(2));
                                gm_b0_1 t29 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t27, t28);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t30 = gm_l4;
                                uint8_t t31 = ((t30 == ((uint8_t)92ULL)));
                                if (!t31) {
                                    goto gm_lb8;
                                }
                                void * t32 = gm_l1;
                                gm_b16_8 t33;
                                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s3p8gug7bvl1p));
                                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(2));
                                gm_b0_1 t34 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t32, t33);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t35 = gm_l4;
                                uint8_t t36 = ((t35 == ((uint8_t)10ULL)));
                                if (!t36) {
                                    goto gm_lb9;
                                }
                                void * t37 = gm_l1;
                                gm_b16_8 t38;
                                GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s6gt8b7hsisgu));
                                GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(2));
                                gm_b0_1 t39 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t37, t38);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            {
                                uint8_t t40 = gm_l4;
                                uint8_t t41 = ((t40 == ((uint8_t)13ULL)));
                                if (!t41) {
                                    goto gm_lb10;
                                }
                                void * t42 = gm_l1;
                                gm_b16_8 t43;
                                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s9cb6j5ok7bdk));
                                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(2));
                                gm_b0_1 t44 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t42, t43);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                uint8_t t45 = gm_l4;
                                uint8_t t46 = ((t45 == ((uint8_t)9ULL)));
                                if (!t46) {
                                    goto gm_lb11;
                                }
                                void * t47 = gm_l1;
                                gm_b16_8 t48;
                                GM_ST(void *, (uint8_t *)&t48, (void *)(gm_s22g482qk7a40));
                                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(2));
                                gm_b0_1 t49 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t47, t48);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t50 = gm_l4;
                                uint8_t t51 = ((t50 == ((uint8_t)0ULL)));
                                if (!t51) {
                                    goto gm_lb12;
                                }
                                void * t52 = gm_l1;
                                gm_b16_8 t53;
                                GM_ST(void *, (uint8_t *)&t53, (void *)(gm_s2v5amvfkfoll));
                                GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(2));
                                gm_b0_1 t54 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t52, t53);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb12:;
                            {
                                uint8_t t55 = gm_l4;
                                uint8_t t56 = (t55 < ((uint8_t)32ULL));
                                if (t56) {
                                    gm_l5 = ((uint8_t)1);
                                } else {
                                    uint8_t t57 = gm_l4;
                                    uint8_t t58 = ((t57 == ((uint8_t)127ULL)));
                                    gm_l5 = t58;
                                }
                                uint8_t t59 = gm_l5;
                                if (t59) {
                                    void * t60 = gm_l1;
                                    uint8_t t61 = gm_l4;
                                    gm_t9qkh0rsooc8d t62;
                                    GM_ST(uint8_t, ((uint8_t *)&t62 + 0), t61);
                                    gm_b0_1 t63 = gm_f_write_kki8q0t_sso7d0d((void *)NULL, cx, NULL, t60, t62);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                } else {
                                    void * t64 = gm_l1;
                                    uint8_t t65 = gm_l4;
                                    gm_b0_1 t66 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t64, t65);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 354, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 353, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t67 = gm_l3;
            uint64_t t68 = (uint64_t)((uint64_t)t67 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t68;
        }
    }
gm_lb1:;
    void * t69 = gm_l1;
    gm_b0_1 t70 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t69, ((uint8_t)34ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_float_literal_b8f27pc(void *env, gm_node *cx, gm_node *inst, double a0, uint16_t a1, void * a2) {
    struct gm_fr_write_float_literal_b8f27pc F;
    double gm_l0; /* x */
    uint16_t gm_l1; /* bits */
    void * gm_l2; /* out */
    uint64_t gm_l3; /* start */
    GM_STACK_CHECK(&F, 386u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l4;
    uint8_t gm_l5;
    gm_tf5srh4mp4b3i gm_l6;
    void * t9 = gm_l2;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
    gm_l3 = t10;
    double t11 = gm_l0;
    {
        {
            uint16_t t12 = gm_l1;
            uint8_t t13 = ((t12 == ((uint16_t)32ULL)));
            if (!t13) {
                goto gm_lb2;
            }
            double t14 = gm_l0;
            double t15 = gm_l0;
            double t16 = (t14 - t15);
            uint8_t t17 = ((t16 == ((double)0e0)));
            if (!t17) {
                goto gm_lb2;
            }
            double t18 = gm_l0;
            float t19 = (float)((double)t18);
            gm_tdqbns26udv5e t20;
            GM_ST(float, ((uint8_t *)&t20 + 0), t19);
            gm_b16_8 t21 = gm_f_format_e5gmhe7((void *)NULL, cx, NULL, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
            gm_l4 = t22;
            goto gm_lb1;
        }
gm_lb2:;
        double t23 = gm_l0;
        gm_tidu2er0d7h95 t24;
        GM_ST(double, ((uint8_t *)&t24 + 0), t23);
        gm_b16_8 t25 = gm_f_format_gu67n99((void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        gm_l4 = t26;
    }
gm_lb1:;
    gm_b16_8 t27 = gm_l4;
    void * t28 = gm_l2;
    gm_b0_1 t29 = gm_f_write_float_text_pvnkvij((void *)NULL, cx, NULL, t11, t27, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            void * t30 = gm_l2;
            void * t31 = GM_LD(void *, ((uint8_t *)t30));
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t30) + 8));
            uint64_t t33 = gm_l3;
            uint64_t t34 = (uintptr_t)t33;
            uint64_t t35 = (uintptr_t)t32;
            if (t34 > t35 || t35 > (uintptr_t)t32) gm_trap_slice(t34, t35, t32, gm_srcp2qdr7uqsmui, 264, 8);
            uint64_t t36 = ((uintptr_t)t32) - (uintptr_t)t33;
            gm_b16_8 t37;
            GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t31 + (uintptr_t)t33 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
            gm_tf5srh4mp4b3i t39 = gm_f_index_of_hdeg351(t38, ((uint8_t)46ULL));
            gm_l6 = t39;
            {
                {
                    uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                    if (t40) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 264, 8);
            }
gm_lb5:;
            uint8_t t41 = gm_l5;
            if (!t41) {
                goto gm_lb4;
            }
            double t42 = gm_l0;
            double t43 = gm_l0;
            double t44 = (t42 - t43);
            uint8_t t45 = ((t44 == ((double)0e0)));
            if (!t45) {
                goto gm_lb4;
            }
            void * t46 = gm_l2;
            gm_b16_8 t47;
            GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sc1a16455dk1f));
            GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(2));
            gm_b0_1 t48 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t46, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_float_literal_b8f27pc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, double a0, uint16_t a1, void * a2) {
    struct gm_fr_write_float_literal_b8f27pc F;
    double gm_l0; /* x */
    uint16_t gm_l1; /* bits */
    void * gm_l2; /* out */
    uint64_t gm_l3; /* start */
    GM_STACK_CHECK(&F, 386u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l4;
    uint8_t gm_l5;
    gm_tf5srh4mp4b3i gm_l6;
    void * t9 = gm_l2;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
    gm_l3 = t10;
    double t11 = gm_l0;
    {
        {
            uint16_t t12 = gm_l1;
            uint8_t t13 = ((t12 == ((uint16_t)32ULL)));
            if (!t13) {
                goto gm_lb2;
            }
            double t14 = gm_l0;
            double t15 = gm_l0;
            double t16 = (t14 - t15);
            uint8_t t17 = ((t16 == ((double)0e0)));
            if (!t17) {
                goto gm_lb2;
            }
            double t18 = gm_l0;
            float t19 = (float)((double)t18);
            gm_tdqbns26udv5e t20;
            GM_ST(float, ((uint8_t *)&t20 + 0), t19);
            gm_b16_8 t21 = gm_f_format_e5gmhe7_s8bq5vr((void *)NULL, cx, NULL, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
            gm_l4 = t22;
            goto gm_lb1;
        }
gm_lb2:;
        double t23 = gm_l0;
        gm_tidu2er0d7h95 t24;
        GM_ST(double, ((uint8_t *)&t24 + 0), t23);
        gm_b16_8 t25 = gm_f_format_gu67n99_s8bq5vr((void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        gm_l4 = t26;
    }
gm_lb1:;
    gm_b16_8 t27 = gm_l4;
    void * t28 = gm_l2;
    gm_b0_1 t29 = gm_f_write_float_text_pvnkvij_s8bq5vr((void *)NULL, cx, NULL, t11, t27, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            void * t30 = gm_l2;
            void * t31 = GM_LD(void *, ((uint8_t *)t30));
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t30) + 8));
            uint64_t t33 = gm_l3;
            uint64_t t34 = (uintptr_t)t33;
            uint64_t t35 = (uintptr_t)t32;
            if (t34 > t35 || t35 > (uintptr_t)t32) gm_trap_slice(t34, t35, t32, gm_srcp2qdr7uqsmui, 264, 8);
            uint64_t t36 = ((uintptr_t)t32) - (uintptr_t)t33;
            gm_b16_8 t37;
            GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t31 + (uintptr_t)t33 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
            gm_tf5srh4mp4b3i t39 = gm_f_index_of_hdeg351(t38, ((uint8_t)46ULL));
            gm_l6 = t39;
            {
                {
                    uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                    if (t40) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 264, 8);
            }
gm_lb5:;
            uint8_t t41 = gm_l5;
            if (!t41) {
                goto gm_lb4;
            }
            double t42 = gm_l0;
            double t43 = gm_l0;
            double t44 = (t42 - t43);
            uint8_t t45 = ((t44 == ((double)0e0)));
            if (!t45) {
                goto gm_lb4;
            }
            void * t46 = gm_l2;
            gm_b16_8 t47;
            GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sc1a16455dk1f));
            GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(2));
            gm_b0_1 t48 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t46, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_float_literal_b8f27pc_sso7d0d(void *env, gm_node *cx, gm_node *inst, double a0, uint16_t a1, void * a2) {
    struct gm_fr_write_float_literal_b8f27pc F;
    double gm_l0; /* x */
    uint16_t gm_l1; /* bits */
    void * gm_l2; /* out */
    uint64_t gm_l3; /* start */
    GM_STACK_CHECK(&F, 386u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l4;
    uint8_t gm_l5;
    gm_tf5srh4mp4b3i gm_l6;
    void * t9 = gm_l2;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
    gm_l3 = t10;
    double t11 = gm_l0;
    {
        {
            uint16_t t12 = gm_l1;
            uint8_t t13 = ((t12 == ((uint16_t)32ULL)));
            if (!t13) {
                goto gm_lb2;
            }
            double t14 = gm_l0;
            double t15 = gm_l0;
            double t16 = (t14 - t15);
            uint8_t t17 = ((t16 == ((double)0e0)));
            if (!t17) {
                goto gm_lb2;
            }
            double t18 = gm_l0;
            float t19 = (float)((double)t18);
            gm_tdqbns26udv5e t20;
            GM_ST(float, ((uint8_t *)&t20 + 0), t19);
            gm_b16_8 t21 = gm_f_format_e5gmhe7_sso7d0d((void *)NULL, cx, NULL, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
            gm_l4 = t22;
            goto gm_lb1;
        }
gm_lb2:;
        double t23 = gm_l0;
        gm_tidu2er0d7h95 t24;
        GM_ST(double, ((uint8_t *)&t24 + 0), t23);
        gm_b16_8 t25 = gm_f_format_gu67n99_sso7d0d((void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        gm_l4 = t26;
    }
gm_lb1:;
    gm_b16_8 t27 = gm_l4;
    void * t28 = gm_l2;
    gm_b0_1 t29 = gm_f_write_float_text_pvnkvij_sso7d0d((void *)NULL, cx, NULL, t11, t27, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            void * t30 = gm_l2;
            void * t31 = GM_LD(void *, ((uint8_t *)t30));
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t30) + 8));
            uint64_t t33 = gm_l3;
            uint64_t t34 = (uintptr_t)t33;
            uint64_t t35 = (uintptr_t)t32;
            if (t34 > t35 || t35 > (uintptr_t)t32) gm_trap_slice(t34, t35, t32, gm_srcp2qdr7uqsmui, 264, 8);
            uint64_t t36 = ((uintptr_t)t32) - (uintptr_t)t33;
            gm_b16_8 t37;
            GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t31 + (uintptr_t)t33 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
            gm_tf5srh4mp4b3i t39 = gm_f_index_of_hdeg351(t38, ((uint8_t)46ULL));
            gm_l6 = t39;
            {
                {
                    uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                    if (t40) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 264, 8);
            }
gm_lb5:;
            uint8_t t41 = gm_l5;
            if (!t41) {
                goto gm_lb4;
            }
            double t42 = gm_l0;
            double t43 = gm_l0;
            double t44 = (t42 - t43);
            uint8_t t45 = ((t44 == ((double)0e0)));
            if (!t45) {
                goto gm_lb4;
            }
            void * t46 = gm_l2;
            gm_b16_8 t47;
            GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sc1a16455dk1f));
            GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(2));
            gm_b0_1 t48 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t46, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_write_float_text_pvnkvij(void *env, gm_node *cx, gm_node *inst, double a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_write_float_text_pvnkvij F;
    double gm_l0; /* x */
    gm_b16_8 gm_l1; /* text */
    void * gm_l2; /* out */
    uint64_t gm_l3; /* e */
    gm_b16_8 gm_l4; /* mantissa */
    int64_t gm_l5; /* exp */
    uint8_t gm_l6; /* negative */
    int64_t gm_l8; /* point */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    uint8_t gm_l12; /* c */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* k */
    GM_STACK_CHECK(&F, 1368u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l18;
    gm_tf5srh4mp4b3i gm_l19;
    uint8_t gm_l20;
    gm_tf5srh4mp4b3i gm_l21;
    {
        {
            double t19 = gm_l0;
            double t20 = gm_l0;
            double t21 = (t19 - t20);
            uint8_t t22 = (!(t21 == ((double)0e0)));
            if (!t22) {
                goto gm_lb2;
            }
            double t23 = gm_l0;
            double t24 = gm_l0;
            uint8_t t25 = ((t23 == t24));
            if (!t25) {
                goto gm_lb2;
            }
            void * t26 = gm_l2;
            double t27 = gm_l0;
            uint8_t t28 = (t27 < ((double)0e0));
            if (t28) {
                gm_b16_8 t29;
                GM_ST(void *, (uint8_t *)&t29, (void *)(gm_segch6a5dme9u));
                GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(4));
                gm_l18 = t29;
            } else {
                gm_b16_8 t30;
                GM_ST(void *, (uint8_t *)&t30, (void *)(gm_sns75reqq32d2));
                GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(3));
                gm_l18 = t30;
            }
            gm_b16_8 t31 = gm_l18;
            gm_b0_1 t32 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t26, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    double t33 = gm_l0;
    double t34 = gm_l0;
    uint8_t t35 = (!(t33 == t34));
    if (t35) {
        void * t36 = gm_l2;
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s0lrfrtvffhu7));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(3));
        gm_b0_1 t38 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t39 = gm_l1;
    gm_tf5srh4mp4b3i t40 = gm_f_index_of_hdeg351(t39, ((uint8_t)101ULL));
    gm_l19 = t40;
    uint8_t t41 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
    if (t41) {
        uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
        gm_l3 = t42;
    } else {
        void * t43 = gm_l2;
        gm_b16_8 t44 = gm_l1;
        gm_b0_1 t45 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t46 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t48 = gm_l3;
    uint64_t t49 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t50 = (uintptr_t)t48;
    if (t49 > t50 || t50 > (uintptr_t)t47) gm_trap_slice(t49, t50, t47, gm_srcp2qdr7uqsmui, 283, 17);
    uint64_t t51 = ((uintptr_t)t48) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t52;
    GM_ST(void *, (uint8_t *)&t52, (void *)(((uint8_t *)t46 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(t51));
    gm_l4 = t52;
    void * t53 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t55 = gm_l3;
    uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
    if (o57) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 284, 32);
    uint64_t t58 = r56;
    uint64_t t59 = (uintptr_t)t58;
    uint64_t t60 = (uintptr_t)t54;
    if (t59 > t60 || t60 > (uintptr_t)t54) gm_trap_slice(t59, t60, t54, gm_srcp2qdr7uqsmui, 284, 27);
    uint64_t t61 = ((uintptr_t)t54) - (uintptr_t)t58;
    gm_b16_8 t62;
    GM_ST(void *, (uint8_t *)&t62, (void *)(((uint8_t *)t53 + (uintptr_t)t58 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(t61));
    int64_t t63 = gm_f_parse_exponent_4uekfcv(t62);
    gm_l5 = t63;
    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint8_t t65 = (t64 > ((uint64_t)0ULL));
    if (t65) {
        void * t66 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)t66) + (uintptr_t)((uint64_t)0ULL) * 1));
        uint8_t t69 = ((t68 == ((uint8_t)45ULL)));
        gm_l20 = t69;
    } else {
        gm_l20 = ((uint8_t)0);
    }
    uint8_t t70 = gm_l20;
    gm_l6 = t70;
    uint8_t t71 = gm_l6;
    if (t71) {
        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t74 = (uintptr_t)((uint64_t)1ULL);
        uint64_t t75 = (uintptr_t)t73;
        if (t74 > t75 || t75 > (uintptr_t)t73) gm_trap_slice(t74, t75, t73, gm_srcp2qdr7uqsmui, 286, 30);
        uint64_t t76 = ((uintptr_t)t73) - (uintptr_t)((uint64_t)1ULL);
        gm_b16_8 t77;
        GM_ST(void *, (uint8_t *)&t77, (void *)(((uint8_t *)t72 + (uintptr_t)((uint64_t)1ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(t76));
        gm_l4 = t77;
    }
    gm_trqfvmjtt4sij t78;
    gm_f_list_uvfu1k1((void *)&t78, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t78;
    uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    if (!((uint64_t)(t79) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcp2qdr7uqsmui, 288, 18);
    int64_t t80 = (int64_t)t79;
    gm_l8 = t80;
    gm_b16_8 t81 = gm_l4;
    gm_l9 = t81;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t82 = gm_l10;
            uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t84 = (t82 < t83);
            if (!t84) {
                goto gm_lb3;
            }
            {
                uint64_t t85 = gm_l10;
                void * t86 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t88 = gm_l10;
                uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)t86) + (uintptr_t)t88 * 1));
                gm_tf5srh4mp4b3i t90;
                GM_ST(uint8_t, (uint8_t *)&t90 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t90 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t90 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t90 + 0), t85);
                GM_ST(uint8_t, ((uint8_t *)&t90 + 8), t89);
                gm_l21 = t90;
                {
                    {
                        uint64_t t91 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                        gm_l11 = t91;
                        uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 8));
                        gm_l12 = t92;
                        uint8_t t93 = gm_l12;
                        uint8_t t94 = ((t93 == ((uint8_t)46ULL)));
                        if (t94) {
                            uint64_t t95 = gm_l11;
                            if (!((uint64_t)(t95) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcp2qdr7uqsmui, 291, 21);
                            int64_t t96 = (int64_t)t95;
                            gm_l8 = t96;
                        } else {
                            void * t97 = (void *)((uint8_t *)&F.l7);
                            uint8_t t98 = gm_l12;
                            gm_b0_1 t99 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t97, t98);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 289, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t100 = gm_l10;
            uint64_t t101 = (uint64_t)((uint64_t)t100 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t101;
        }
    }
gm_lb3:;
    int64_t t102 = gm_l8;
    int64_t t103 = gm_l5;
    int64_t r104; bool o105 = __builtin_add_overflow(t102, t103, &r104);
    if (o105) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 296, 5);
    int64_t t106 = r104;
    gm_l8 = t106;
    uint8_t t107 = gm_l6;
    if (t107) {
        void * t108 = gm_l2;
        gm_b0_1 t109 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t108, ((uint8_t)45ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    int64_t t110 = gm_l8;
    uint8_t t111 = (t110 <= ((int64_t)0LL));
    if (t111) {
        void * t112 = gm_l2;
        gm_b16_8 t113;
        GM_ST(void *, (uint8_t *)&t113, (void *)(gm_sjq55q61p743j));
        GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(2));
        gm_b0_1 t114 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t112, t113);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = ((uint64_t)0ULL);
        int64_t t115 = gm_l8;
        if (t115 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 300, 22);
        int64_t t116 = (int64_t)((uint64_t)0 - (uint64_t)t115);
        uint64_t t117;
        memset(&t117, 0, sizeof t117); memcpy(&t117, ((uint8_t *)&t116), sizeof t117 < 8 ? sizeof t117 : 8);
        uint64_t t118 = (uint64_t)t117;
        gm_l13 = t118;
        {
            for (;;) {
                uint64_t t119 = gm_l14;
                uint64_t t120 = gm_l13;
                uint8_t t121 = (t119 < t120);
                if (!t121) {
                    goto gm_lb8;
                }
                {
                    {
                        {
                            void * t122 = gm_l2;
                            gm_b0_1 t123 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t122, ((uint8_t)48ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 300, 9);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t124 = gm_l14;
                uint64_t t125 = (uint64_t)((uint64_t)t124 + (uint64_t)((uint64_t)1ULL));
                gm_l14 = t125;
            }
        }
gm_lb8:;
        void * t126 = gm_l2;
        gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
        gm_b0_1 t129 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t126, t128);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        int64_t t130 = gm_l8;
        uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
        int64_t t132 = (int64_t)t131;
        uint8_t t133 = (t130 >= t132);
        if (t133) {
            void * t134 = gm_l2;
            gm_b16_8 t135 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
            gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&t135));
            gm_b0_1 t137 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t134, t136);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = ((uint64_t)0ULL);
            int64_t t138 = gm_l8;
            uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            int64_t t140 = (int64_t)t139;
            int64_t r141; bool o142 = __builtin_sub_overflow(t138, t140, &r141);
            if (o142) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 304, 22);
            int64_t t143 = r141;
            uint64_t t144;
            memset(&t144, 0, sizeof t144); memcpy(&t144, ((uint8_t *)&t143), sizeof t144 < 8 ? sizeof t144 : 8);
            uint64_t t145 = (uint64_t)t144;
            gm_l15 = t145;
            {
                for (;;) {
                    uint64_t t146 = gm_l16;
                    uint64_t t147 = gm_l15;
                    uint8_t t148 = (t146 < t147);
                    if (!t148) {
                        goto gm_lb13;
                    }
                    {
                        {
                            {
                                void * t149 = gm_l2;
                                gm_b0_1 t150 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t149, ((uint8_t)48ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 304, 9);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t151 = gm_l16;
                    uint64_t t152 = (uint64_t)((uint64_t)t151 + (uint64_t)((uint64_t)1ULL));
                    gm_l16 = t152;
                }
            }
gm_lb13:;
        } else {
            int64_t t153 = gm_l8;
            uint64_t t154;
            memset(&t154, 0, sizeof t154); memcpy(&t154, ((uint8_t *)&t153), sizeof t154 < 8 ? sizeof t154 : 8);
            uint64_t t155 = (uint64_t)t154;
            gm_l17 = t155;
            void * t156 = gm_l2;
            void * t157 = GM_LD(void *, ((uint8_t *)&F.l7));
            uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            uint64_t t159 = gm_l17;
            uint64_t t160 = (uintptr_t)((uint64_t)0ULL);
            uint64_t t161 = (uintptr_t)t159;
            if (t160 > t161 || t161 > (uintptr_t)t158) gm_trap_slice(t160, t161, t158, gm_srcp2qdr7uqsmui, 307, 20);
            uint64_t t162 = ((uintptr_t)t159) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t163;
            GM_ST(void *, (uint8_t *)&t163, (void *)(((uint8_t *)t157 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(t162));
            gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&t163));
            gm_b0_1 t165 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t156, t164);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t166 = gm_l2;
            gm_b0_1 t167 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t166, ((uint8_t)46ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t168 = gm_l2;
            void * t169 = GM_LD(void *, ((uint8_t *)&F.l7));
            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            uint64_t t171 = gm_l17;
            uint64_t t172 = (uintptr_t)t171;
            uint64_t t173 = (uintptr_t)t170;
            if (t172 > t173 || t173 > (uintptr_t)t170) gm_trap_slice(t172, t173, t170, gm_srcp2qdr7uqsmui, 309, 20);
            uint64_t t174 = ((uintptr_t)t170) - (uintptr_t)t171;
            gm_b16_8 t175;
            GM_ST(void *, (uint8_t *)&t175, (void *)(((uint8_t *)t169 + (uintptr_t)t171 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(t174));
            gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&t175));
            gm_b0_1 t177 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t168, t176);
            if (gm_unw.kind) {
                goto gm_lad;
            }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_float_text_pvnkvij_s8bq5vr(void *env, gm_node *cx, gm_node *inst, double a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_write_float_text_pvnkvij F;
    double gm_l0; /* x */
    gm_b16_8 gm_l1; /* text */
    void * gm_l2; /* out */
    uint64_t gm_l3; /* e */
    gm_b16_8 gm_l4; /* mantissa */
    int64_t gm_l5; /* exp */
    uint8_t gm_l6; /* negative */
    int64_t gm_l8; /* point */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    uint8_t gm_l12; /* c */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* k */
    GM_STACK_CHECK(&F, 1368u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l18;
    gm_tf5srh4mp4b3i gm_l19;
    uint8_t gm_l20;
    gm_tf5srh4mp4b3i gm_l21;
    {
        {
            double t19 = gm_l0;
            double t20 = gm_l0;
            double t21 = (t19 - t20);
            uint8_t t22 = (!(t21 == ((double)0e0)));
            if (!t22) {
                goto gm_lb2;
            }
            double t23 = gm_l0;
            double t24 = gm_l0;
            uint8_t t25 = ((t23 == t24));
            if (!t25) {
                goto gm_lb2;
            }
            void * t26 = gm_l2;
            double t27 = gm_l0;
            uint8_t t28 = (t27 < ((double)0e0));
            if (t28) {
                gm_b16_8 t29;
                GM_ST(void *, (uint8_t *)&t29, (void *)(gm_segch6a5dme9u));
                GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(4));
                gm_l18 = t29;
            } else {
                gm_b16_8 t30;
                GM_ST(void *, (uint8_t *)&t30, (void *)(gm_sns75reqq32d2));
                GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(3));
                gm_l18 = t30;
            }
            gm_b16_8 t31 = gm_l18;
            gm_b0_1 t32 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t26, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    double t33 = gm_l0;
    double t34 = gm_l0;
    uint8_t t35 = (!(t33 == t34));
    if (t35) {
        void * t36 = gm_l2;
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s0lrfrtvffhu7));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(3));
        gm_b0_1 t38 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t39 = gm_l1;
    gm_tf5srh4mp4b3i t40 = gm_f_index_of_hdeg351(t39, ((uint8_t)101ULL));
    gm_l19 = t40;
    uint8_t t41 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
    if (t41) {
        uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
        gm_l3 = t42;
    } else {
        void * t43 = gm_l2;
        gm_b16_8 t44 = gm_l1;
        gm_b0_1 t45 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t46 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t48 = gm_l3;
    uint64_t t49 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t50 = (uintptr_t)t48;
    if (t49 > t50 || t50 > (uintptr_t)t47) gm_trap_slice(t49, t50, t47, gm_srcp2qdr7uqsmui, 283, 17);
    uint64_t t51 = ((uintptr_t)t48) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t52;
    GM_ST(void *, (uint8_t *)&t52, (void *)(((uint8_t *)t46 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(t51));
    gm_l4 = t52;
    void * t53 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t55 = gm_l3;
    uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
    if (o57) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 284, 32);
    uint64_t t58 = r56;
    uint64_t t59 = (uintptr_t)t58;
    uint64_t t60 = (uintptr_t)t54;
    if (t59 > t60 || t60 > (uintptr_t)t54) gm_trap_slice(t59, t60, t54, gm_srcp2qdr7uqsmui, 284, 27);
    uint64_t t61 = ((uintptr_t)t54) - (uintptr_t)t58;
    gm_b16_8 t62;
    GM_ST(void *, (uint8_t *)&t62, (void *)(((uint8_t *)t53 + (uintptr_t)t58 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(t61));
    int64_t t63 = gm_f_parse_exponent_4uekfcv(t62);
    gm_l5 = t63;
    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint8_t t65 = (t64 > ((uint64_t)0ULL));
    if (t65) {
        void * t66 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)t66) + (uintptr_t)((uint64_t)0ULL) * 1));
        uint8_t t69 = ((t68 == ((uint8_t)45ULL)));
        gm_l20 = t69;
    } else {
        gm_l20 = ((uint8_t)0);
    }
    uint8_t t70 = gm_l20;
    gm_l6 = t70;
    uint8_t t71 = gm_l6;
    if (t71) {
        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t74 = (uintptr_t)((uint64_t)1ULL);
        uint64_t t75 = (uintptr_t)t73;
        if (t74 > t75 || t75 > (uintptr_t)t73) gm_trap_slice(t74, t75, t73, gm_srcp2qdr7uqsmui, 286, 30);
        uint64_t t76 = ((uintptr_t)t73) - (uintptr_t)((uint64_t)1ULL);
        gm_b16_8 t77;
        GM_ST(void *, (uint8_t *)&t77, (void *)(((uint8_t *)t72 + (uintptr_t)((uint64_t)1ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(t76));
        gm_l4 = t77;
    }
    gm_trqfvmjtt4sij t78;
    gm_f_list_uvfu1k1_s8bq5vr((void *)&t78, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t78;
    uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    if (!((uint64_t)(t79) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcp2qdr7uqsmui, 288, 18);
    int64_t t80 = (int64_t)t79;
    gm_l8 = t80;
    gm_b16_8 t81 = gm_l4;
    gm_l9 = t81;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t82 = gm_l10;
            uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t84 = (t82 < t83);
            if (!t84) {
                goto gm_lb3;
            }
            {
                uint64_t t85 = gm_l10;
                void * t86 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t88 = gm_l10;
                uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)t86) + (uintptr_t)t88 * 1));
                gm_tf5srh4mp4b3i t90;
                GM_ST(uint8_t, (uint8_t *)&t90 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t90 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t90 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t90 + 0), t85);
                GM_ST(uint8_t, ((uint8_t *)&t90 + 8), t89);
                gm_l21 = t90;
                {
                    {
                        uint64_t t91 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                        gm_l11 = t91;
                        uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 8));
                        gm_l12 = t92;
                        uint8_t t93 = gm_l12;
                        uint8_t t94 = ((t93 == ((uint8_t)46ULL)));
                        if (t94) {
                            uint64_t t95 = gm_l11;
                            if (!((uint64_t)(t95) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcp2qdr7uqsmui, 291, 21);
                            int64_t t96 = (int64_t)t95;
                            gm_l8 = t96;
                        } else {
                            void * t97 = (void *)((uint8_t *)&F.l7);
                            uint8_t t98 = gm_l12;
                            gm_b0_1 t99 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t97, t98);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 289, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t100 = gm_l10;
            uint64_t t101 = (uint64_t)((uint64_t)t100 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t101;
        }
    }
gm_lb3:;
    int64_t t102 = gm_l8;
    int64_t t103 = gm_l5;
    int64_t r104; bool o105 = __builtin_add_overflow(t102, t103, &r104);
    if (o105) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 296, 5);
    int64_t t106 = r104;
    gm_l8 = t106;
    uint8_t t107 = gm_l6;
    if (t107) {
        void * t108 = gm_l2;
        gm_b0_1 t109 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t108, ((uint8_t)45ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    int64_t t110 = gm_l8;
    uint8_t t111 = (t110 <= ((int64_t)0LL));
    if (t111) {
        void * t112 = gm_l2;
        gm_b16_8 t113;
        GM_ST(void *, (uint8_t *)&t113, (void *)(gm_sjq55q61p743j));
        GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(2));
        gm_b0_1 t114 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t112, t113);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = ((uint64_t)0ULL);
        int64_t t115 = gm_l8;
        if (t115 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 300, 22);
        int64_t t116 = (int64_t)((uint64_t)0 - (uint64_t)t115);
        uint64_t t117;
        memset(&t117, 0, sizeof t117); memcpy(&t117, ((uint8_t *)&t116), sizeof t117 < 8 ? sizeof t117 : 8);
        uint64_t t118 = (uint64_t)t117;
        gm_l13 = t118;
        {
            for (;;) {
                uint64_t t119 = gm_l14;
                uint64_t t120 = gm_l13;
                uint8_t t121 = (t119 < t120);
                if (!t121) {
                    goto gm_lb8;
                }
                {
                    {
                        {
                            void * t122 = gm_l2;
                            gm_b0_1 t123 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t122, ((uint8_t)48ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 300, 9);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t124 = gm_l14;
                uint64_t t125 = (uint64_t)((uint64_t)t124 + (uint64_t)((uint64_t)1ULL));
                gm_l14 = t125;
            }
        }
gm_lb8:;
        void * t126 = gm_l2;
        gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
        gm_b0_1 t129 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t126, t128);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        int64_t t130 = gm_l8;
        uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
        int64_t t132 = (int64_t)t131;
        uint8_t t133 = (t130 >= t132);
        if (t133) {
            void * t134 = gm_l2;
            gm_b16_8 t135 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
            gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&t135));
            gm_b0_1 t137 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t134, t136);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = ((uint64_t)0ULL);
            int64_t t138 = gm_l8;
            uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            int64_t t140 = (int64_t)t139;
            int64_t r141; bool o142 = __builtin_sub_overflow(t138, t140, &r141);
            if (o142) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 304, 22);
            int64_t t143 = r141;
            uint64_t t144;
            memset(&t144, 0, sizeof t144); memcpy(&t144, ((uint8_t *)&t143), sizeof t144 < 8 ? sizeof t144 : 8);
            uint64_t t145 = (uint64_t)t144;
            gm_l15 = t145;
            {
                for (;;) {
                    uint64_t t146 = gm_l16;
                    uint64_t t147 = gm_l15;
                    uint8_t t148 = (t146 < t147);
                    if (!t148) {
                        goto gm_lb13;
                    }
                    {
                        {
                            {
                                void * t149 = gm_l2;
                                gm_b0_1 t150 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t149, ((uint8_t)48ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 304, 9);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t151 = gm_l16;
                    uint64_t t152 = (uint64_t)((uint64_t)t151 + (uint64_t)((uint64_t)1ULL));
                    gm_l16 = t152;
                }
            }
gm_lb13:;
        } else {
            int64_t t153 = gm_l8;
            uint64_t t154;
            memset(&t154, 0, sizeof t154); memcpy(&t154, ((uint8_t *)&t153), sizeof t154 < 8 ? sizeof t154 : 8);
            uint64_t t155 = (uint64_t)t154;
            gm_l17 = t155;
            void * t156 = gm_l2;
            void * t157 = GM_LD(void *, ((uint8_t *)&F.l7));
            uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            uint64_t t159 = gm_l17;
            uint64_t t160 = (uintptr_t)((uint64_t)0ULL);
            uint64_t t161 = (uintptr_t)t159;
            if (t160 > t161 || t161 > (uintptr_t)t158) gm_trap_slice(t160, t161, t158, gm_srcp2qdr7uqsmui, 307, 20);
            uint64_t t162 = ((uintptr_t)t159) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t163;
            GM_ST(void *, (uint8_t *)&t163, (void *)(((uint8_t *)t157 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(t162));
            gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&t163));
            gm_b0_1 t165 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t156, t164);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t166 = gm_l2;
            gm_b0_1 t167 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t166, ((uint8_t)46ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t168 = gm_l2;
            void * t169 = GM_LD(void *, ((uint8_t *)&F.l7));
            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            uint64_t t171 = gm_l17;
            uint64_t t172 = (uintptr_t)t171;
            uint64_t t173 = (uintptr_t)t170;
            if (t172 > t173 || t173 > (uintptr_t)t170) gm_trap_slice(t172, t173, t170, gm_srcp2qdr7uqsmui, 309, 20);
            uint64_t t174 = ((uintptr_t)t170) - (uintptr_t)t171;
            gm_b16_8 t175;
            GM_ST(void *, (uint8_t *)&t175, (void *)(((uint8_t *)t169 + (uintptr_t)t171 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(t174));
            gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&t175));
            gm_b0_1 t177 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t168, t176);
            if (gm_unw.kind) {
                goto gm_lad;
            }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_float_text_pvnkvij_sso7d0d(void *env, gm_node *cx, gm_node *inst, double a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_write_float_text_pvnkvij F;
    double gm_l0; /* x */
    gm_b16_8 gm_l1; /* text */
    void * gm_l2; /* out */
    uint64_t gm_l3; /* e */
    gm_b16_8 gm_l4; /* mantissa */
    int64_t gm_l5; /* exp */
    uint8_t gm_l6; /* negative */
    int64_t gm_l8; /* point */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    uint8_t gm_l12; /* c */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* k */
    GM_STACK_CHECK(&F, 1368u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l18;
    gm_tf5srh4mp4b3i gm_l19;
    uint8_t gm_l20;
    gm_tf5srh4mp4b3i gm_l21;
    {
        {
            double t19 = gm_l0;
            double t20 = gm_l0;
            double t21 = (t19 - t20);
            uint8_t t22 = (!(t21 == ((double)0e0)));
            if (!t22) {
                goto gm_lb2;
            }
            double t23 = gm_l0;
            double t24 = gm_l0;
            uint8_t t25 = ((t23 == t24));
            if (!t25) {
                goto gm_lb2;
            }
            void * t26 = gm_l2;
            double t27 = gm_l0;
            uint8_t t28 = (t27 < ((double)0e0));
            if (t28) {
                gm_b16_8 t29;
                GM_ST(void *, (uint8_t *)&t29, (void *)(gm_segch6a5dme9u));
                GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(4));
                gm_l18 = t29;
            } else {
                gm_b16_8 t30;
                GM_ST(void *, (uint8_t *)&t30, (void *)(gm_sns75reqq32d2));
                GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(3));
                gm_l18 = t30;
            }
            gm_b16_8 t31 = gm_l18;
            gm_b0_1 t32 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t26, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    double t33 = gm_l0;
    double t34 = gm_l0;
    uint8_t t35 = (!(t33 == t34));
    if (t35) {
        void * t36 = gm_l2;
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s0lrfrtvffhu7));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(3));
        gm_b0_1 t38 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t39 = gm_l1;
    gm_tf5srh4mp4b3i t40 = gm_f_index_of_hdeg351(t39, ((uint8_t)101ULL));
    gm_l19 = t40;
    uint8_t t41 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
    if (t41) {
        uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
        gm_l3 = t42;
    } else {
        void * t43 = gm_l2;
        gm_b16_8 t44 = gm_l1;
        gm_b0_1 t45 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t46 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t48 = gm_l3;
    uint64_t t49 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t50 = (uintptr_t)t48;
    if (t49 > t50 || t50 > (uintptr_t)t47) gm_trap_slice(t49, t50, t47, gm_srcp2qdr7uqsmui, 283, 17);
    uint64_t t51 = ((uintptr_t)t48) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t52;
    GM_ST(void *, (uint8_t *)&t52, (void *)(((uint8_t *)t46 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(t51));
    gm_l4 = t52;
    void * t53 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t55 = gm_l3;
    uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
    if (o57) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 284, 32);
    uint64_t t58 = r56;
    uint64_t t59 = (uintptr_t)t58;
    uint64_t t60 = (uintptr_t)t54;
    if (t59 > t60 || t60 > (uintptr_t)t54) gm_trap_slice(t59, t60, t54, gm_srcp2qdr7uqsmui, 284, 27);
    uint64_t t61 = ((uintptr_t)t54) - (uintptr_t)t58;
    gm_b16_8 t62;
    GM_ST(void *, (uint8_t *)&t62, (void *)(((uint8_t *)t53 + (uintptr_t)t58 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(t61));
    int64_t t63 = gm_f_parse_exponent_4uekfcv(t62);
    gm_l5 = t63;
    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint8_t t65 = (t64 > ((uint64_t)0ULL));
    if (t65) {
        void * t66 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)t66) + (uintptr_t)((uint64_t)0ULL) * 1));
        uint8_t t69 = ((t68 == ((uint8_t)45ULL)));
        gm_l20 = t69;
    } else {
        gm_l20 = ((uint8_t)0);
    }
    uint8_t t70 = gm_l20;
    gm_l6 = t70;
    uint8_t t71 = gm_l6;
    if (t71) {
        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t74 = (uintptr_t)((uint64_t)1ULL);
        uint64_t t75 = (uintptr_t)t73;
        if (t74 > t75 || t75 > (uintptr_t)t73) gm_trap_slice(t74, t75, t73, gm_srcp2qdr7uqsmui, 286, 30);
        uint64_t t76 = ((uintptr_t)t73) - (uintptr_t)((uint64_t)1ULL);
        gm_b16_8 t77;
        GM_ST(void *, (uint8_t *)&t77, (void *)(((uint8_t *)t72 + (uintptr_t)((uint64_t)1ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(t76));
        gm_l4 = t77;
    }
    gm_trqfvmjtt4sij t78;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t78, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l7 = t78;
    uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    if (!((uint64_t)(t79) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcp2qdr7uqsmui, 288, 18);
    int64_t t80 = (int64_t)t79;
    gm_l8 = t80;
    gm_b16_8 t81 = gm_l4;
    gm_l9 = t81;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t82 = gm_l10;
            uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t84 = (t82 < t83);
            if (!t84) {
                goto gm_lb3;
            }
            {
                uint64_t t85 = gm_l10;
                void * t86 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t88 = gm_l10;
                uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)t86) + (uintptr_t)t88 * 1));
                gm_tf5srh4mp4b3i t90;
                GM_ST(uint8_t, (uint8_t *)&t90 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t90 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t90 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t90 + 0), t85);
                GM_ST(uint8_t, ((uint8_t *)&t90 + 8), t89);
                gm_l21 = t90;
                {
                    {
                        uint64_t t91 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                        gm_l11 = t91;
                        uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 8));
                        gm_l12 = t92;
                        uint8_t t93 = gm_l12;
                        uint8_t t94 = ((t93 == ((uint8_t)46ULL)));
                        if (t94) {
                            uint64_t t95 = gm_l11;
                            if (!((uint64_t)(t95) <= 9223372036854775807ULL)) gm_trap("integer conversion out of range", gm_srcp2qdr7uqsmui, 291, 21);
                            int64_t t96 = (int64_t)t95;
                            gm_l8 = t96;
                        } else {
                            void * t97 = (void *)((uint8_t *)&F.l7);
                            uint8_t t98 = gm_l12;
                            gm_b0_1 t99 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t97, t98);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 289, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t100 = gm_l10;
            uint64_t t101 = (uint64_t)((uint64_t)t100 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t101;
        }
    }
gm_lb3:;
    int64_t t102 = gm_l8;
    int64_t t103 = gm_l5;
    int64_t r104; bool o105 = __builtin_add_overflow(t102, t103, &r104);
    if (o105) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 296, 5);
    int64_t t106 = r104;
    gm_l8 = t106;
    uint8_t t107 = gm_l6;
    if (t107) {
        void * t108 = gm_l2;
        gm_b0_1 t109 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t108, ((uint8_t)45ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    int64_t t110 = gm_l8;
    uint8_t t111 = (t110 <= ((int64_t)0LL));
    if (t111) {
        void * t112 = gm_l2;
        gm_b16_8 t113;
        GM_ST(void *, (uint8_t *)&t113, (void *)(gm_sjq55q61p743j));
        GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(2));
        gm_b0_1 t114 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t112, t113);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = ((uint64_t)0ULL);
        int64_t t115 = gm_l8;
        if (t115 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 300, 22);
        int64_t t116 = (int64_t)((uint64_t)0 - (uint64_t)t115);
        uint64_t t117;
        memset(&t117, 0, sizeof t117); memcpy(&t117, ((uint8_t *)&t116), sizeof t117 < 8 ? sizeof t117 : 8);
        uint64_t t118 = (uint64_t)t117;
        gm_l13 = t118;
        {
            for (;;) {
                uint64_t t119 = gm_l14;
                uint64_t t120 = gm_l13;
                uint8_t t121 = (t119 < t120);
                if (!t121) {
                    goto gm_lb8;
                }
                {
                    {
                        {
                            void * t122 = gm_l2;
                            gm_b0_1 t123 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t122, ((uint8_t)48ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 300, 9);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t124 = gm_l14;
                uint64_t t125 = (uint64_t)((uint64_t)t124 + (uint64_t)((uint64_t)1ULL));
                gm_l14 = t125;
            }
        }
gm_lb8:;
        void * t126 = gm_l2;
        gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
        gm_b0_1 t129 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t126, t128);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        int64_t t130 = gm_l8;
        uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
        int64_t t132 = (int64_t)t131;
        uint8_t t133 = (t130 >= t132);
        if (t133) {
            void * t134 = gm_l2;
            gm_b16_8 t135 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
            gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&t135));
            gm_b0_1 t137 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t134, t136);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = ((uint64_t)0ULL);
            int64_t t138 = gm_l8;
            uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            int64_t t140 = (int64_t)t139;
            int64_t r141; bool o142 = __builtin_sub_overflow(t138, t140, &r141);
            if (o142) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 304, 22);
            int64_t t143 = r141;
            uint64_t t144;
            memset(&t144, 0, sizeof t144); memcpy(&t144, ((uint8_t *)&t143), sizeof t144 < 8 ? sizeof t144 : 8);
            uint64_t t145 = (uint64_t)t144;
            gm_l15 = t145;
            {
                for (;;) {
                    uint64_t t146 = gm_l16;
                    uint64_t t147 = gm_l15;
                    uint8_t t148 = (t146 < t147);
                    if (!t148) {
                        goto gm_lb13;
                    }
                    {
                        {
                            {
                                void * t149 = gm_l2;
                                gm_b0_1 t150 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t149, ((uint8_t)48ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 304, 9);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t151 = gm_l16;
                    uint64_t t152 = (uint64_t)((uint64_t)t151 + (uint64_t)((uint64_t)1ULL));
                    gm_l16 = t152;
                }
            }
gm_lb13:;
        } else {
            int64_t t153 = gm_l8;
            uint64_t t154;
            memset(&t154, 0, sizeof t154); memcpy(&t154, ((uint8_t *)&t153), sizeof t154 < 8 ? sizeof t154 : 8);
            uint64_t t155 = (uint64_t)t154;
            gm_l17 = t155;
            void * t156 = gm_l2;
            void * t157 = GM_LD(void *, ((uint8_t *)&F.l7));
            uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            uint64_t t159 = gm_l17;
            uint64_t t160 = (uintptr_t)((uint64_t)0ULL);
            uint64_t t161 = (uintptr_t)t159;
            if (t160 > t161 || t161 > (uintptr_t)t158) gm_trap_slice(t160, t161, t158, gm_srcp2qdr7uqsmui, 307, 20);
            uint64_t t162 = ((uintptr_t)t159) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t163;
            GM_ST(void *, (uint8_t *)&t163, (void *)(((uint8_t *)t157 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(t162));
            gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&t163));
            gm_b0_1 t165 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t156, t164);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t166 = gm_l2;
            gm_b0_1 t167 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t166, ((uint8_t)46ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t168 = gm_l2;
            void * t169 = GM_LD(void *, ((uint8_t *)&F.l7));
            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            uint64_t t171 = gm_l17;
            uint64_t t172 = (uintptr_t)t171;
            uint64_t t173 = (uintptr_t)t170;
            if (t172 > t173 || t173 > (uintptr_t)t170) gm_trap_slice(t172, t173, t170, gm_srcp2qdr7uqsmui, 309, 20);
            uint64_t t174 = ((uintptr_t)t170) - (uintptr_t)t171;
            gm_b16_8 t175;
            GM_ST(void *, (uint8_t *)&t175, (void *)(((uint8_t *)t169 + (uintptr_t)t171 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(t174));
            gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&t175));
            gm_b0_1 t177 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t168, t176);
            if (gm_unw.kind) {
                goto gm_lad;
            }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_int_lq1ktof(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2) {
    struct gm_fr_write_int_lq1ktof F;
    gm_b16_8 gm_l0; /* b */
    uint8_t gm_l1; /* signed */
    void * gm_l2; /* out */
    unsigned __int128 gm_l3; /* v */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint8_t gm_l7; /* c */
    uint64_t gm_l9; /* n */
    GM_STACK_CHECK(&F, 690u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l10;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_b16_8 t17 = gm_l0;
    gm_l4 = t17;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l5;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                uint64_t t21 = gm_l5;
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t24 = gm_l5;
                uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)t22) + (uintptr_t)t24 * 1));
                gm_tf5srh4mp4b3i t26;
                GM_ST(uint8_t, (uint8_t *)&t26 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t26 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t26 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t26 + 0), t21);
                GM_ST(uint8_t, ((uint8_t *)&t26 + 8), t25);
                gm_l10 = t26;
                {
                    {
                        uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                        gm_l6 = t27;
                        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 8));
                        gm_l7 = t28;
                        unsigned __int128 t29 = gm_l3;
                        uint8_t t30 = gm_l7;
                        unsigned __int128 t31 = (unsigned __int128)t30;
                        uint64_t t32 = gm_l6;
                        uint64_t r33; bool o34 = __builtin_mul_overflow(t32, ((uint64_t)8ULL), &r33);
                        if (o34) gm_trap("integer overflow in `*`", gm_srcp2qdr7uqsmui, 326, 53);
                        uint64_t t35 = r33;
                        unsigned __int128 t36 = (unsigned __int128)t35;
                        unsigned __int128 n37 = (unsigned __int128)t36;
                        if (n37 >= 128) gm_trap_shift((uint64_t)n37, "u128", gm_srcp2qdr7uqsmui, 326, 37);
                        unsigned __int128 r38 = (unsigned __int128)((unsigned __int128)t31 << (int)n37);
                        bool o39 = (unsigned __int128)(r38 >> (int)n37) != t31;
                        if (o39) gm_trap("integer overflow in `<<`", gm_srcp2qdr7uqsmui, 326, 37);
                        unsigned __int128 t40 = r38;
                        unsigned __int128 t41 = (unsigned __int128)(t29 | t40);
                        gm_l3 = t41;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 326, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t42 = gm_l5;
            uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t43;
        }
    }
gm_lb1:;
    {
        {
            uint8_t t44 = gm_l1;
            if (!t44) {
                goto gm_lb7;
            }
            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t46 = (t45 > ((uint64_t)0ULL));
            if (!t46) {
                goto gm_lb7;
            }
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t48 = (t47 < ((uint64_t)16ULL));
            if (!t48) {
                goto gm_lb7;
            }
            void * t49 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t x54 = t51;
            uint64_t r52 = (uint64_t)(x54 - ((uint64_t)1ULL)); bool o53 = r52 > x54;
            if (o53) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 327, 50);
            uint64_t t55 = r52;
            if ((uintptr_t)t55 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t55, t50, gm_srcp2qdr7uqsmui, 327, 48);
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t49) + (uintptr_t)t55 * 1));
            uint8_t t57 = (t56 >= ((uint8_t)128ULL));
            if (!t57) {
                goto gm_lb7;
            }
            unsigned __int128 t58 = gm_l3;
            unsigned __int128 t59 = (unsigned __int128)~((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t r61; bool o62 = __builtin_mul_overflow(t60, ((uint64_t)8ULL), &r61);
            if (o62) gm_trap("integer overflow in `*`", gm_srcp2qdr7uqsmui, 329, 32);
            uint64_t t63 = r61;
            unsigned __int128 t64 = (unsigned __int128)t63;
            unsigned __int128 n65 = (unsigned __int128)t64;
            if (n65 >= 128) gm_trap_shift((uint64_t)n65, "u128", gm_srcp2qdr7uqsmui, 329, 14);
            unsigned __int128 t66 = (unsigned __int128)((unsigned __int128)t59 << (int)n65);
            unsigned __int128 t67 = (unsigned __int128)(t58 | t66);
            gm_l3 = t67;
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        {
            uint8_t t68 = gm_l1;
            if (!t68) {
                goto gm_lb9;
            }
            unsigned __int128 t69 = gm_l3;
            unsigned __int128 n70 = (unsigned __int128)((uint64_t)127ULL);
            if (n70 >= 128) gm_trap_shift((uint64_t)n70, "u128", gm_srcp2qdr7uqsmui, 331, 19);
            unsigned __int128 t71 = (unsigned __int128)(t69 >> (int)n70);
            uint8_t t72 = ((t71 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
            if (!t72) {
                goto gm_lb9;
            }
            void * t73 = gm_l2;
            gm_b0_1 t74 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t73, ((uint8_t)45ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            unsigned __int128 t75 = gm_l3;
            unsigned __int128 t76 = (unsigned __int128)~t75;
            unsigned __int128 t77 = (unsigned __int128)((unsigned __int128)t76 + (unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
            gm_l3 = t77;
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    memset(((uint8_t *)&F.l8), 0, 40);
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb10;
            }
            {
                uint64_t t78 = gm_l9;
                if ((uintptr_t)t78 >= (uintptr_t)(((uint64_t)40ULL))) gm_trap_index((uintptr_t)t78, ((uint64_t)40ULL), gm_srcp2qdr7uqsmui, 338, 9);
                unsigned __int128 t79 = gm_l3;
                if (((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)) == 0) gm_trap("division by zero", gm_srcp2qdr7uqsmui, 338, 28);
                unsigned __int128 t80 = (unsigned __int128)(t79 % ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)));
                if (!((unsigned __int128)(t80) <= (((unsigned __int128)0ULL << 64) | 255ULL))) gm_trap("integer conversion out of range", gm_srcp2qdr7uqsmui, 338, 27);
                uint8_t t81 = (uint8_t)t80;
                uint8_t r82; bool o83 = __builtin_add_overflow(((uint8_t)48ULL), t81, &r82);
                if (o83) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 338, 21);
                uint8_t t84 = r82;
                GM_ST(uint8_t, (((uint8_t *)&F.l8) + (uintptr_t)t78 * 1), t84);
                uint64_t t85 = gm_l9;
                uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                if (o87) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 339, 9);
                uint64_t t88 = r86;
                gm_l9 = t88;
                unsigned __int128 t89 = gm_l3;
                if (((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)) == 0) gm_trap("division by zero", gm_srcp2qdr7uqsmui, 340, 9);
                unsigned __int128 t90 = (unsigned __int128)(t89 / ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)));
                gm_l3 = t90;
                unsigned __int128 t91 = gm_l3;
                uint8_t t92 = ((t91 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                if (t92) {
                    goto gm_lb10;
                }
            }
gm_lb12:;
        }
    }
gm_lb10:;
    {
        for (;;) {
            uint64_t t93 = gm_l9;
            uint8_t t94 = (t93 > ((uint64_t)0ULL));
            if (!t94) {
                goto gm_lb13;
            }
            {
                uint64_t t95 = gm_l9;
                uint64_t x98 = t95;
                uint64_t r96 = (uint64_t)(x98 - ((uint64_t)1ULL)); bool o97 = r96 > x98;
                if (o97) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 344, 9);
                uint64_t t99 = r96;
                gm_l9 = t99;
                void * t100 = gm_l2;
                uint64_t t101 = gm_l9;
                if ((uintptr_t)t101 >= (uintptr_t)(((uint64_t)40ULL))) gm_trap_index((uintptr_t)t101, ((uint64_t)40ULL), gm_srcp2qdr7uqsmui, 345, 18);
                uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + (uintptr_t)t101 * 1));
                gm_b0_1 t103 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t100, t102);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb15:;
        }
    }
gm_lb13:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_write_int_lq1ktof_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2) {
    struct gm_fr_write_int_lq1ktof F;
    gm_b16_8 gm_l0; /* b */
    uint8_t gm_l1; /* signed */
    void * gm_l2; /* out */
    unsigned __int128 gm_l3; /* v */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint8_t gm_l7; /* c */
    uint64_t gm_l9; /* n */
    GM_STACK_CHECK(&F, 690u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l10;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_b16_8 t17 = gm_l0;
    gm_l4 = t17;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l5;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                uint64_t t21 = gm_l5;
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t24 = gm_l5;
                uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)t22) + (uintptr_t)t24 * 1));
                gm_tf5srh4mp4b3i t26;
                GM_ST(uint8_t, (uint8_t *)&t26 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t26 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t26 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t26 + 0), t21);
                GM_ST(uint8_t, ((uint8_t *)&t26 + 8), t25);
                gm_l10 = t26;
                {
                    {
                        uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                        gm_l6 = t27;
                        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 8));
                        gm_l7 = t28;
                        unsigned __int128 t29 = gm_l3;
                        uint8_t t30 = gm_l7;
                        unsigned __int128 t31 = (unsigned __int128)t30;
                        uint64_t t32 = gm_l6;
                        uint64_t r33; bool o34 = __builtin_mul_overflow(t32, ((uint64_t)8ULL), &r33);
                        if (o34) gm_trap("integer overflow in `*`", gm_srcp2qdr7uqsmui, 326, 53);
                        uint64_t t35 = r33;
                        unsigned __int128 t36 = (unsigned __int128)t35;
                        unsigned __int128 n37 = (unsigned __int128)t36;
                        if (n37 >= 128) gm_trap_shift((uint64_t)n37, "u128", gm_srcp2qdr7uqsmui, 326, 37);
                        unsigned __int128 r38 = (unsigned __int128)((unsigned __int128)t31 << (int)n37);
                        bool o39 = (unsigned __int128)(r38 >> (int)n37) != t31;
                        if (o39) gm_trap("integer overflow in `<<`", gm_srcp2qdr7uqsmui, 326, 37);
                        unsigned __int128 t40 = r38;
                        unsigned __int128 t41 = (unsigned __int128)(t29 | t40);
                        gm_l3 = t41;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 326, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t42 = gm_l5;
            uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t43;
        }
    }
gm_lb1:;
    {
        {
            uint8_t t44 = gm_l1;
            if (!t44) {
                goto gm_lb7;
            }
            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t46 = (t45 > ((uint64_t)0ULL));
            if (!t46) {
                goto gm_lb7;
            }
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t48 = (t47 < ((uint64_t)16ULL));
            if (!t48) {
                goto gm_lb7;
            }
            void * t49 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t x54 = t51;
            uint64_t r52 = (uint64_t)(x54 - ((uint64_t)1ULL)); bool o53 = r52 > x54;
            if (o53) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 327, 50);
            uint64_t t55 = r52;
            if ((uintptr_t)t55 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t55, t50, gm_srcp2qdr7uqsmui, 327, 48);
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t49) + (uintptr_t)t55 * 1));
            uint8_t t57 = (t56 >= ((uint8_t)128ULL));
            if (!t57) {
                goto gm_lb7;
            }
            unsigned __int128 t58 = gm_l3;
            unsigned __int128 t59 = (unsigned __int128)~((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t r61; bool o62 = __builtin_mul_overflow(t60, ((uint64_t)8ULL), &r61);
            if (o62) gm_trap("integer overflow in `*`", gm_srcp2qdr7uqsmui, 329, 32);
            uint64_t t63 = r61;
            unsigned __int128 t64 = (unsigned __int128)t63;
            unsigned __int128 n65 = (unsigned __int128)t64;
            if (n65 >= 128) gm_trap_shift((uint64_t)n65, "u128", gm_srcp2qdr7uqsmui, 329, 14);
            unsigned __int128 t66 = (unsigned __int128)((unsigned __int128)t59 << (int)n65);
            unsigned __int128 t67 = (unsigned __int128)(t58 | t66);
            gm_l3 = t67;
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        {
            uint8_t t68 = gm_l1;
            if (!t68) {
                goto gm_lb9;
            }
            unsigned __int128 t69 = gm_l3;
            unsigned __int128 n70 = (unsigned __int128)((uint64_t)127ULL);
            if (n70 >= 128) gm_trap_shift((uint64_t)n70, "u128", gm_srcp2qdr7uqsmui, 331, 19);
            unsigned __int128 t71 = (unsigned __int128)(t69 >> (int)n70);
            uint8_t t72 = ((t71 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
            if (!t72) {
                goto gm_lb9;
            }
            void * t73 = gm_l2;
            gm_b0_1 t74 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t73, ((uint8_t)45ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            unsigned __int128 t75 = gm_l3;
            unsigned __int128 t76 = (unsigned __int128)~t75;
            unsigned __int128 t77 = (unsigned __int128)((unsigned __int128)t76 + (unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
            gm_l3 = t77;
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    memset(((uint8_t *)&F.l8), 0, 40);
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb10;
            }
            {
                uint64_t t78 = gm_l9;
                if ((uintptr_t)t78 >= (uintptr_t)(((uint64_t)40ULL))) gm_trap_index((uintptr_t)t78, ((uint64_t)40ULL), gm_srcp2qdr7uqsmui, 338, 9);
                unsigned __int128 t79 = gm_l3;
                if (((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)) == 0) gm_trap("division by zero", gm_srcp2qdr7uqsmui, 338, 28);
                unsigned __int128 t80 = (unsigned __int128)(t79 % ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)));
                if (!((unsigned __int128)(t80) <= (((unsigned __int128)0ULL << 64) | 255ULL))) gm_trap("integer conversion out of range", gm_srcp2qdr7uqsmui, 338, 27);
                uint8_t t81 = (uint8_t)t80;
                uint8_t r82; bool o83 = __builtin_add_overflow(((uint8_t)48ULL), t81, &r82);
                if (o83) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 338, 21);
                uint8_t t84 = r82;
                GM_ST(uint8_t, (((uint8_t *)&F.l8) + (uintptr_t)t78 * 1), t84);
                uint64_t t85 = gm_l9;
                uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                if (o87) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 339, 9);
                uint64_t t88 = r86;
                gm_l9 = t88;
                unsigned __int128 t89 = gm_l3;
                if (((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)) == 0) gm_trap("division by zero", gm_srcp2qdr7uqsmui, 340, 9);
                unsigned __int128 t90 = (unsigned __int128)(t89 / ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)));
                gm_l3 = t90;
                unsigned __int128 t91 = gm_l3;
                uint8_t t92 = ((t91 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                if (t92) {
                    goto gm_lb10;
                }
            }
gm_lb12:;
        }
    }
gm_lb10:;
    {
        for (;;) {
            uint64_t t93 = gm_l9;
            uint8_t t94 = (t93 > ((uint64_t)0ULL));
            if (!t94) {
                goto gm_lb13;
            }
            {
                uint64_t t95 = gm_l9;
                uint64_t x98 = t95;
                uint64_t r96 = (uint64_t)(x98 - ((uint64_t)1ULL)); bool o97 = r96 > x98;
                if (o97) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 344, 9);
                uint64_t t99 = r96;
                gm_l9 = t99;
                void * t100 = gm_l2;
                uint64_t t101 = gm_l9;
                if ((uintptr_t)t101 >= (uintptr_t)(((uint64_t)40ULL))) gm_trap_index((uintptr_t)t101, ((uint64_t)40ULL), gm_srcp2qdr7uqsmui, 345, 18);
                uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + (uintptr_t)t101 * 1));
                gm_b0_1 t103 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t100, t102);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb15:;
        }
    }
gm_lb13:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_write_int_lq1ktof_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1, void * a2) {
    struct gm_fr_write_int_lq1ktof F;
    gm_b16_8 gm_l0; /* b */
    uint8_t gm_l1; /* signed */
    void * gm_l2; /* out */
    unsigned __int128 gm_l3; /* v */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint8_t gm_l7; /* c */
    uint64_t gm_l9; /* n */
    GM_STACK_CHECK(&F, 690u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l10;
    gm_l3 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    gm_b16_8 t17 = gm_l0;
    gm_l4 = t17;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l5;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                uint64_t t21 = gm_l5;
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t24 = gm_l5;
                uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)t22) + (uintptr_t)t24 * 1));
                gm_tf5srh4mp4b3i t26;
                GM_ST(uint8_t, (uint8_t *)&t26 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t26 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t26 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t26 + 0), t21);
                GM_ST(uint8_t, ((uint8_t *)&t26 + 8), t25);
                gm_l10 = t26;
                {
                    {
                        uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                        gm_l6 = t27;
                        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 8));
                        gm_l7 = t28;
                        unsigned __int128 t29 = gm_l3;
                        uint8_t t30 = gm_l7;
                        unsigned __int128 t31 = (unsigned __int128)t30;
                        uint64_t t32 = gm_l6;
                        uint64_t r33; bool o34 = __builtin_mul_overflow(t32, ((uint64_t)8ULL), &r33);
                        if (o34) gm_trap("integer overflow in `*`", gm_srcp2qdr7uqsmui, 326, 53);
                        uint64_t t35 = r33;
                        unsigned __int128 t36 = (unsigned __int128)t35;
                        unsigned __int128 n37 = (unsigned __int128)t36;
                        if (n37 >= 128) gm_trap_shift((uint64_t)n37, "u128", gm_srcp2qdr7uqsmui, 326, 37);
                        unsigned __int128 r38 = (unsigned __int128)((unsigned __int128)t31 << (int)n37);
                        bool o39 = (unsigned __int128)(r38 >> (int)n37) != t31;
                        if (o39) gm_trap("integer overflow in `<<`", gm_srcp2qdr7uqsmui, 326, 37);
                        unsigned __int128 t40 = r38;
                        unsigned __int128 t41 = (unsigned __int128)(t29 | t40);
                        gm_l3 = t41;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp2qdr7uqsmui, 326, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t42 = gm_l5;
            uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t43;
        }
    }
gm_lb1:;
    {
        {
            uint8_t t44 = gm_l1;
            if (!t44) {
                goto gm_lb7;
            }
            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t46 = (t45 > ((uint64_t)0ULL));
            if (!t46) {
                goto gm_lb7;
            }
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t48 = (t47 < ((uint64_t)16ULL));
            if (!t48) {
                goto gm_lb7;
            }
            void * t49 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t x54 = t51;
            uint64_t r52 = (uint64_t)(x54 - ((uint64_t)1ULL)); bool o53 = r52 > x54;
            if (o53) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 327, 50);
            uint64_t t55 = r52;
            if ((uintptr_t)t55 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t55, t50, gm_srcp2qdr7uqsmui, 327, 48);
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t49) + (uintptr_t)t55 * 1));
            uint8_t t57 = (t56 >= ((uint8_t)128ULL));
            if (!t57) {
                goto gm_lb7;
            }
            unsigned __int128 t58 = gm_l3;
            unsigned __int128 t59 = (unsigned __int128)~((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t r61; bool o62 = __builtin_mul_overflow(t60, ((uint64_t)8ULL), &r61);
            if (o62) gm_trap("integer overflow in `*`", gm_srcp2qdr7uqsmui, 329, 32);
            uint64_t t63 = r61;
            unsigned __int128 t64 = (unsigned __int128)t63;
            unsigned __int128 n65 = (unsigned __int128)t64;
            if (n65 >= 128) gm_trap_shift((uint64_t)n65, "u128", gm_srcp2qdr7uqsmui, 329, 14);
            unsigned __int128 t66 = (unsigned __int128)((unsigned __int128)t59 << (int)n65);
            unsigned __int128 t67 = (unsigned __int128)(t58 | t66);
            gm_l3 = t67;
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        {
            uint8_t t68 = gm_l1;
            if (!t68) {
                goto gm_lb9;
            }
            unsigned __int128 t69 = gm_l3;
            unsigned __int128 n70 = (unsigned __int128)((uint64_t)127ULL);
            if (n70 >= 128) gm_trap_shift((uint64_t)n70, "u128", gm_srcp2qdr7uqsmui, 331, 19);
            unsigned __int128 t71 = (unsigned __int128)(t69 >> (int)n70);
            uint8_t t72 = ((t71 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
            if (!t72) {
                goto gm_lb9;
            }
            void * t73 = gm_l2;
            gm_b0_1 t74 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t73, ((uint8_t)45ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            unsigned __int128 t75 = gm_l3;
            unsigned __int128 t76 = (unsigned __int128)~t75;
            unsigned __int128 t77 = (unsigned __int128)((unsigned __int128)t76 + (unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
            gm_l3 = t77;
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    memset(((uint8_t *)&F.l8), 0, 40);
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb10;
            }
            {
                uint64_t t78 = gm_l9;
                if ((uintptr_t)t78 >= (uintptr_t)(((uint64_t)40ULL))) gm_trap_index((uintptr_t)t78, ((uint64_t)40ULL), gm_srcp2qdr7uqsmui, 338, 9);
                unsigned __int128 t79 = gm_l3;
                if (((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)) == 0) gm_trap("division by zero", gm_srcp2qdr7uqsmui, 338, 28);
                unsigned __int128 t80 = (unsigned __int128)(t79 % ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)));
                if (!((unsigned __int128)(t80) <= (((unsigned __int128)0ULL << 64) | 255ULL))) gm_trap("integer conversion out of range", gm_srcp2qdr7uqsmui, 338, 27);
                uint8_t t81 = (uint8_t)t80;
                uint8_t r82; bool o83 = __builtin_add_overflow(((uint8_t)48ULL), t81, &r82);
                if (o83) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 338, 21);
                uint8_t t84 = r82;
                GM_ST(uint8_t, (((uint8_t *)&F.l8) + (uintptr_t)t78 * 1), t84);
                uint64_t t85 = gm_l9;
                uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                if (o87) gm_trap("integer overflow in `+`", gm_srcp2qdr7uqsmui, 339, 9);
                uint64_t t88 = r86;
                gm_l9 = t88;
                unsigned __int128 t89 = gm_l3;
                if (((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)) == 0) gm_trap("division by zero", gm_srcp2qdr7uqsmui, 340, 9);
                unsigned __int128 t90 = (unsigned __int128)(t89 / ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 10ULL)));
                gm_l3 = t90;
                unsigned __int128 t91 = gm_l3;
                uint8_t t92 = ((t91 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                if (t92) {
                    goto gm_lb10;
                }
            }
gm_lb12:;
        }
    }
gm_lb10:;
    {
        for (;;) {
            uint64_t t93 = gm_l9;
            uint8_t t94 = (t93 > ((uint64_t)0ULL));
            if (!t94) {
                goto gm_lb13;
            }
            {
                uint64_t t95 = gm_l9;
                uint64_t x98 = t95;
                uint64_t r96 = (uint64_t)(x98 - ((uint64_t)1ULL)); bool o97 = r96 > x98;
                if (o97) gm_trap("integer overflow in `-`", gm_srcp2qdr7uqsmui, 344, 9);
                uint64_t t99 = r96;
                gm_l9 = t99;
                void * t100 = gm_l2;
                uint64_t t101 = gm_l9;
                if ((uintptr_t)t101 >= (uintptr_t)(((uint64_t)40ULL))) gm_trap_index((uintptr_t)t101, ((uint64_t)40ULL), gm_srcp2qdr7uqsmui, 345, 18);
                uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + (uintptr_t)t101 * 1));
                gm_b0_1 t103 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t100, t102);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb15:;
        }
    }
gm_lb13:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
